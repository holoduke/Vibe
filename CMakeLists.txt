cmake_minimum_required(VERSION 3.24)
option(VIBE_SHADERS_ONLY "Build the game shader variants without engine dependencies" OFF)
if(VIBE_SHADERS_ONLY)
    project(vibe_shaders NONE)
    find_program(Vulkan_GLSLC_EXECUTABLE glslc HINTS "$ENV{VULKAN_SDK}/bin" REQUIRED)
    include(tools/cmake/shaders.cmake)
    return()
endif()
project(vibe CXX)
if(APPLE)
    include(tools/cmake/macos.cmake)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(VIBE_ANIM_SOURCES
    src/anim/types.cpp
    src/anim/skeleton_def.cpp
    src/anim/asset.cpp
    src/anim/finger_tracks.cpp
    src/anim/ozz_runtime.cpp
    src/anim/motion_db.cpp
    src/anim/trajectory.cpp
    src/anim/future_path.cpp
    src/anim/motion_matcher.cpp
    src/anim/inertializer.cpp
    src/anim/airborne.cpp
    src/anim/character_animator.cpp
    src/anim/life_layers.cpp
    src/anim/swim_layer.cpp
    src/anim/kneel_layer.cpp
    src/anim/posture_layer.cpp
    src/anim/hold_layer.cpp
    src/anim/footholds_layer.cpp
    src/anim/injury_layer.cpp
    src/anim/limb_guard.cpp
    src/anim/stance.cpp
    src/anim/stance_layer.cpp
    src/anim/clip_audit.cpp
    src/anim/joint_limits.cpp
    src/anim/gait_harness.cpp
)

option(VIBE_GAIT_ONLY "Build the CPU animation report without Vulkan or the game" OFF)
if(VIBE_GAIT_ONLY)
    include(tools/cmake/gait_only.cmake)
    # Also allow a local hand bake on a machine without the Vulkan SDK. A static
    # library pulls in just the animator, leaving the report's game harness out.
    add_library(vibe_anim STATIC EXCLUDE_FROM_ALL ${VIBE_ANIM_SOURCES}
        src/anim/mbricks_hook.cpp src/anim/mbricks_table.cpp src/game/physics.cpp)
    target_include_directories(vibe_anim PUBLIC src)
    target_compile_definitions(vibe_anim PUBLIC GLM_FORCE_RADIANS GLM_FORCE_DEPTH_ZERO_TO_ONE GLM_ENABLE_EXPERIMENTAL)
    target_link_libraries(vibe_anim PUBLIC glm::glm PRIVATE ozz_animation ozz_base)
    add_executable(vibe_hand_source EXCLUDE_FROM_ALL tools/anim/hand_source.cpp)
    target_link_libraries(vibe_hand_source PRIVATE vibe_anim)
    return()
endif()

# --- How the game is compiled (docs/ARCHITECTURE.md "Build setup"; the configs are in CMakePresets.json) ---
#   dev  (the default; `build/`, what build.ps1 and build/trshot/bld.sh make): every optimisation of
#        one translation unit, no whole-program pass - a changed .cpp is compiled and linked in seconds.
#   ship (-DVIBE_SHIP=ON; `build_ship/`, what a release is made from): the same, plus whole-program
#        optimisation (/GL + /LTCG) and, with VIBE_PGO, profile-guided optimisation (tools/perf/pgo.sh).
option(VIBE_SHIP "A build for players: whole-program optimisation (slow to link)" OFF)
set(VIBE_PGO "off" CACHE STRING "Ship builds: off | instrument (records a profile while it runs) | use (optimises by that profile)")
set_property(CACHE VIBE_PGO PROPERTY STRINGS off instrument use)
option(VIBE_PCH "Precompiled headers for the engine and the tests" ON)

# --- Build speed (docs/ARCHITECTURE.md "Build speed") ---
# The compiler cache: sccache in front of every compile when it is installed (`winget install Mozilla.sccache`).
# A compile whose preprocessed text and switches were seen before - in ANY build folder of this tree - is a
# file copy. Its store is outside the tree (SCCACHE_DIR, default %LOCALAPPDATA%\Mozilla\sccache).
set(VIBE_CCACHE "auto" CACHE STRING "Compiler cache: auto (sccache when installed) | off")
if(NOT VIBE_CCACHE STREQUAL "off" AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    find_program(VIBE_SCCACHE_EXE sccache)
    if(VIBE_SCCACHE_EXE)
        set(CMAKE_C_COMPILER_LAUNCHER "${VIBE_SCCACHE_EXE}")
        set(CMAKE_CXX_COMPILER_LAUNCHER "${VIBE_SCCACHE_EXE}")
    endif()
endif()
# The dependencies' SOURCES are fetched once on a machine, into the shared build's build/_deps, and every other
# build folder reads them from there (their objects are each folder's own): another folder of this tree, AND a
# git worktree of it (the main tree is found through the worktree's common .git folder). No clone per worktree,
# and - the paths being the same - what one worktree compiled of them every other gets from the compiler cache.
# A dependency is declared with vibe_dep(): FetchContent_Declare() plus that look. A pool's copy is taken only
# when it is AT the tag / commit this tree declares (a worktree on another version of a dependency fetches its
# own), and is looked at again at every configure. -DVIBE_OWN_DEPS=ON: always fetch.
set(_vibe_dep_pools "")
# (FetchContent keeps FETCHCONTENT_BASE_DIR in the cache from the first configure on: "not set, or its default")
if(NOT VIBE_OWN_DEPS AND (NOT FETCHCONTENT_BASE_DIR OR FETCHCONTENT_BASE_DIR STREQUAL "${CMAKE_BINARY_DIR}/_deps"))
    if(NOT CMAKE_BINARY_DIR STREQUAL "${CMAKE_SOURCE_DIR}/build")
        list(APPEND _vibe_dep_pools "${CMAKE_SOURCE_DIR}/build/_deps")
    endif()
    find_package(Git QUIET)
    if(Git_FOUND)
        execute_process(COMMAND ${GIT_EXECUTABLE} -C "${CMAKE_SOURCE_DIR}" rev-parse --path-format=absolute --git-common-dir
                        OUTPUT_VARIABLE _vibe_git_common OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _vibe_rc)
        if(_vibe_rc EQUAL 0 AND _vibe_git_common MATCHES "/\\.git$")
            get_filename_component(_vibe_main_tree "${_vibe_git_common}" DIRECTORY)
            if(NOT _vibe_main_tree STREQUAL "${CMAKE_SOURCE_DIR}")
                list(APPEND _vibe_dep_pools "${_vibe_main_tree}/build/_deps")
            endif()
        endif()
    endif()
endif()
function(vibe_dep NAME)
    # (argument by argument: ${ARGN} would drop an empty one - GIT_SUBMODULES "")
    set(_code "FetchContent_Declare(${NAME}")
    math(EXPR _last "${ARGC} - 1")
    foreach(_i RANGE 1 ${_last})
        string(APPEND _code " [==[${ARGV${_i}}]==]")
    endforeach()
    cmake_language(EVAL CODE "${_code})")
    cmake_parse_arguments(D "" "GIT_TAG" "" ${ARGN})
    string(TOLOWER ${NAME} _lc)
    string(TOUPPER ${NAME} _UC)
    # (what an earlier configure took from a pool is looked at again: the pool may be gone, or at another version)
    if(VIBE_DEP_SHARED_${_UC} AND "${FETCHCONTENT_SOURCE_DIR_${_UC}}" STREQUAL "${VIBE_DEP_SHARED_${_UC}}")
        unset(FETCHCONTENT_SOURCE_DIR_${_UC} CACHE)
    endif()
    unset(VIBE_DEP_SHARED_${_UC} CACHE)
    if(FETCHCONTENT_SOURCE_DIR_${_UC})
        return()                       # (given by hand, or by a configure from before 2026-12-13)
    endif()
    foreach(_pool ${_vibe_dep_pools})
        set(_src "${_pool}/${_lc}-src")
        if(NOT EXISTS "${_src}/.git")
            continue()
        endif()
        if(Git_FOUND AND D_GIT_TAG)
            execute_process(COMMAND ${GIT_EXECUTABLE} -C "${_src}" rev-parse HEAD
                            OUTPUT_VARIABLE _have OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
            execute_process(COMMAND ${GIT_EXECUTABLE} -C "${_src}" rev-parse --verify -q "${D_GIT_TAG}^{commit}"
                            OUTPUT_VARIABLE _want OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
            if(NOT _have OR NOT "${_have}" STREQUAL "${_want}")
                message(STATUS "Vibe: ${NAME} in ${_pool} is not at ${D_GIT_TAG} - this folder fetches its own")
                continue()
            endif()
        endif()
        set(FETCHCONTENT_SOURCE_DIR_${_UC} "${_src}" CACHE PATH "shared with ${_pool}" FORCE)
        set(VIBE_DEP_SHARED_${_UC} "${_src}" CACHE INTERNAL "the pool this folder reads ${NAME} from")
        return()
    endforeach()
endfunction()

if(MSVC)
    # /Zc:inline  an inline function nobody calls leaves nothing in the object file (smaller objects, faster link)
    add_compile_options(/W4 /permissive- /Zc:inline)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        add_compile_options(/Zc:preprocessor)      # (clang-cl has the conforming preprocessor always, and no such switch)
    endif()
    # Debug information in every configuration, so the StackWalk-based crash dumper names file:line.
    # /Z7 (in the object file) instead of /Zi (one .pdb the compilers queue up for): parallel
    # compiles do not wait for each other and a precompiled header needs no shared .pdb.
    add_compile_options(/Z7)
    add_link_options(/DEBUG /INCREMENTAL:NO)

    #   /O2        (CMake's Release default) speed: includes /Oi (intrinsics) /Ot /Gy /GF
    #   /Ob3       more inlining than /O2's /Ob2
    #   /Gy /Gw    each function / each global its own section, so /OPT:REF,ICF can drop and fold them
    #   /arch:AVX2 AVX2 + FMA + BMI: the baseline of every CPU that can sit next to a ray-tracing GPU
    #              (src/cpu_check.cpp says so in words on an older CPU instead of an illegal-instruction crash)
    # Left out on purpose:
    #   /fp:fast   bisected to a sky-coloured wash over the picture on the owner's GPU (a per-frame
    #              uniform went wrong), and the server module must give the same numbers on every machine
    #   /Qpar      (was on until 2026-12-03) loops handed to a hidden thread pool that competes with jobs.h
    #   /GS-       the stack cookies stay: the game parses packets from the network; the cost is in the noise
    #   /guard:cf  off (the default): indirect calls are not checked - it costs 1-2 % in call-heavy code
    add_compile_options(
        $<$<CONFIG:Release>:/Ob3>
        $<$<CONFIG:Release>:/Gy>
        $<$<CONFIG:Release>:/Gw>
        $<$<CONFIG:Release>:/arch:AVX2>
    )
    # /DEBUG turns OPT:REF/ICF off by default; re-enable both so unused
    # functions + identical COMDATs get folded out.
    add_link_options(
        $<$<CONFIG:Release>:/OPT:REF>
    )
    # (functions with the same machine code folded into one: not in the dev build, where the code hot reload
    #  - engine/code_hot.h - would swap several at once)
    if(VIBE_SHIP)
        add_link_options($<$<CONFIG:Release>:/OPT:ICF>)
    else()
        add_link_options($<$<CONFIG:Release>:/OPT:NOICF>)
    endif()
    if(VIBE_SHIP)
        add_compile_options($<$<CONFIG:Release>:/GL>)
        add_link_options($<$<CONFIG:Release>:/LTCG>)     # (the profile switches of VIBE_PGO: on the game's exe alone, at the end of this file)
        # (static libraries of /GL objects)
        set(CMAKE_STATIC_LINKER_FLAGS_RELEASE "${CMAKE_STATIC_LINKER_FLAGS_RELEASE} /LTCG")
    endif()
    message(STATUS "Vibe build: ${CMAKE_BUILD_TYPE}, ship=${VIBE_SHIP}, pgo=${VIBE_PGO}, pch=${VIBE_PCH}")
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
    # -ffast-math symmetrically dropped (matches MSVC /fp:fast removal).
    add_compile_options(
        $<$<CONFIG:Release>:-O3>
        $<$<CONFIG:Release>:-flto>
    )
    # AVX2 baseline only on x86_64 — Apple Silicon (arm64) doesn't have it.
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
        add_compile_options($<$<CONFIG:Release>:-march=x86-64-v3>)
    endif()
    add_link_options($<$<CONFIG:Release>:-flto>)
endif()

find_package(Vulkan REQUIRED COMPONENTS glslc)

include(FetchContent)
set(FETCHCONTENT_QUIET FALSE)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
vibe_dep(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.5.1
    GIT_SHALLOW TRUE)

vibe_dep(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.3
    GIT_SHALLOW TRUE)

vibe_dep(vk_bootstrap
    GIT_REPOSITORY https://github.com/charles-lunarg/vk-bootstrap.git
    GIT_TAG v1.4.371
    GIT_SHALLOW TRUE)

vibe_dep(vma
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
    GIT_TAG v3.5.0
    GIT_SHALLOW TRUE)

vibe_dep(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1
    GIT_SHALLOW TRUE)

# Jolt Physics — used for non-player rigid bodies (the player is custom Quake-style).
set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(CROSS_PLATFORM_DETERMINISTIC OFF CACHE BOOL "" FORCE)
set(DOUBLE_PRECISION OFF CACHE BOOL "" FORCE)
# What a game ships of the physics library: no debug renderer, no profiler hooks in every scope, no
# floating-point traps, no serialisation classes (none of them is used by the game; they were on because
# the library only drops them in its own "Distribution" configuration), and its warnings are not errors.
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
set(ENABLE_OBJECT_STREAM OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
# With the compiler cache: the library's objects carry their own debug information (/Z7, as ours do -
# not one shared .pdb, which a cached compile cannot write), and it is built without ITS precompiled
# header (below): a compile with a precompiled header cannot be cached, and these ~300 files never change.
if(CMAKE_CXX_COMPILER_LAUNCHER)
    set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "" FORCE)
endif()
# Skip Jolt's install/export plumbing — it tries to write JoltConfig-$config.cmake
# with a literal $config when its export() runs from inside FetchContent, which
# trips a "$<CONFIG:$Config>" generator-expression error during Generate.
set(ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
vibe_dep(JoltPhysics
    GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
    GIT_TAG v5.7.0
    SOURCE_SUBDIR Build
    GIT_SHALLOW TRUE)

vibe_dep(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.93.1
    GIT_SHALLOW TRUE)

# C11 loaders. TinyGLTF 3 no longer bundles the stb image headers.
vibe_dep(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG 21866938dc8288aec83f31bb02e655a0d3847cd7
    SOURCE_SUBDIR do-not-add)
vibe_dep(tinygltf
    GIT_REPOSITORY https://github.com/syoyo/tinygltf.git
    GIT_TAG v3.1.0 GIT_SHALLOW TRUE SOURCE_SUBDIR do-not-add)
vibe_dep(tinyexr
    GIT_REPOSITORY https://github.com/syoyo/tinyexr.git
    GIT_TAG v3.5.0 GIT_SHALLOW TRUE SOURCE_SUBDIR do-not-add)

# miniaudio — single-header audio engine (MIT-0). Built-in 3D spatial
# sources with WAV/MP3/FLAC decoding; Vorbis comes via the bundled
# stb_vorbis. We pull just the source tree and wire a header-only
# INTERFACE target ourselves; the implementation goes in vma_impl.cpp's
# sibling (audio.cpp) so MINIAUDIO_IMPLEMENTATION lives in exactly one TU.
vibe_dep(miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.26
    GIT_SHALLOW TRUE)

# FastNoiseLite — single-header noise (MIT). Used by the procedural
# terrain generator (src/engine/terrain.cpp).
vibe_dep(fastnoiselite
    GIT_REPOSITORY https://github.com/Auburn/FastNoiseLite.git
    GIT_TAG v1.1.1
    GIT_SHALLOW TRUE)

# ENet - reliable UDP for games (MIT). LAN multiplayer transport (src/engine/net).
vibe_dep(enet
    GIT_REPOSITORY https://github.com/lsalzman/enet.git
    GIT_TAG v1.3.18
    GIT_SHALLOW TRUE)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# meshoptimizer - index / vertex order for the GPU, simplification, meshlets (MIT).
# Used by src/engine/mesh_opt.h; the base for cluster LOD work.
vibe_dep(meshoptimizer
    GIT_REPOSITORY https://github.com/zeux/meshoptimizer.git
    GIT_TAG v1.3
    GIT_SHALLOW TRUE)

# ozz-animation - skeletons, compressed clips, sampling, blending, local-to-model, IK jobs (MIT).
# The character animation library (src/anim) is built on it; it is hidden behind
# anim::IAnimationRuntime. Only the runtime and the offline builders are built.
set(ozz_build_tools OFF CACHE BOOL "" FORCE)
set(ozz_build_fbx OFF CACHE BOOL "" FORCE)
set(ozz_build_gltf OFF CACHE BOOL "" FORCE)
set(ozz_build_data OFF CACHE BOOL "" FORCE)
set(ozz_build_samples OFF CACHE BOOL "" FORCE)
set(ozz_build_howtos OFF CACHE BOOL "" FORCE)
set(ozz_build_tests OFF CACHE BOOL "" FORCE)
set(ozz_build_simd_ref OFF CACHE BOOL "" FORCE)
set(ozz_build_postfix OFF CACHE BOOL "" FORCE)
set(ozz_build_msvc_rt_dll ON CACHE BOOL "" FORCE)
vibe_dep(ozz
    GIT_REPOSITORY https://github.com/guillaumeblanc/ozz-animation.git
    GIT_TAG 0.17.0
    GIT_SHALLOW TRUE)

# Recast & Detour - navigation meshes: voxelised walkable surface, tiles, path queries, moving obstacles (TileCache),
# crowd steering (zlib licence). src/nav builds on it (docs/ARCHITECTURE.md "Navigation"). Only the libraries.
set(RECASTNAVIGATION_DEMO OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_TESTS OFF CACHE BOOL "" FORCE)
set(RECASTNAVIGATION_EXAMPLES OFF CACHE BOOL "" FORCE)
vibe_dep(recastnavigation
    GIT_REPOSITORY https://github.com/recastnavigation/recastnavigation.git
    GIT_TAG v1.6.0
    GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(glfw glm vk_bootstrap vma Catch2 JoltPhysics imgui stb tinygltf tinyexr miniaudio fastnoiselite enet meshoptimizer ozz recastnavigation)
include(tools/cmake/detour_tile_cache.cmake)
# A street can overlap more than 63 separate walkable regions in the
# apartments above it. This is Recast's temporary region list, independent
# of the number of compressed layers in a finished navigation tile.
target_compile_definitions(Recast PRIVATE RC_MAX_LAYERS_DEF=192)
enable_language(C)
include(tools/cmake/miniz.cmake)
add_library(vibe_gltf STATIC ${tinygltf_SOURCE_DIR}/tiny_gltf_v3.c)
target_compile_definitions(vibe_gltf PRIVATE TINYGLTF3_ENABLE_FS)
target_include_directories(vibe_gltf PUBLIC ${tinygltf_SOURCE_DIR})
file(GLOB _exr_sources "${tinyexr_SOURCE_DIR}/src/*.c")
add_library(tinyexr STATIC ${_exr_sources} ${tinyexr_SOURCE_DIR}/deps/zstd/tinyexr_zstd.c)
target_include_directories(tinyexr PUBLIC ${tinyexr_SOURCE_DIR}/include
    PRIVATE ${tinyexr_SOURCE_DIR}/src ${tinyexr_SOURCE_DIR}/deps/math ${tinyexr_SOURCE_DIR}/deps/zstd)
set_target_properties(tinyexr vibe_gltf PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
if(CMAKE_C_COMPILER_ID STREQUAL "MSVC")
    target_compile_options(tinyexr PRIVATE /experimental:c11atomics "/FI${CMAKE_CURRENT_SOURCE_DIR}/tools/cmake/exr_msvc.h")
endif()

if(MSVC)
    foreach(_t Recast Detour DetourTileCache DetourCrowd DebugUtils)
        if(TARGET ${_t})
            target_compile_options(${_t} PRIVATE /W0)
        endif()
    endforeach()
endif()
# Jolt is built with warnings as errors; at link-time code generation its vehicle sources warn
# that a __forceinline operator delete was not inlined (C4714) - harmless, but it failed the link.
if(TARGET Jolt AND CMAKE_CXX_COMPILER_LAUNCHER)
    set_target_properties(Jolt PROPERTIES DISABLE_PRECOMPILE_HEADERS ON)
endif()
# clang-cl (./build.ps1 -Clang): the animation library asks for every warning there is, as errors.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    foreach(_t ozz_base ozz_animation ozz_animation_offline ozz_geometry ozz_options)
        if(TARGET ${_t})
            target_compile_options(${_t} PRIVATE -Wno-everything -Wno-error)
        endif()
    endforeach()
endif()
if(MSVC AND TARGET Jolt)
    target_compile_options(Jolt PRIVATE /wd4714)
endif()

# The vendors' SDKs under external/ (370 + 280 MB) are read from the MAIN tree in a git worktree - no copy per work folder, and
# the same path everywhere, so the compile cache can share what includes them. A submodule only when the main tree's is at
# the commit this tree declares; else, or with -DVIBE_OWN_DEPS=ON, this tree's own.
function(vibe_external OUT NAME)
    set(_dir "${CMAKE_SOURCE_DIR}/external/${NAME}")
    file(GLOB _there "${_vibe_main_tree}/external/${NAME}/*")
    if(_vibe_main_tree AND _there AND NOT VIBE_OWN_DEPS)
        execute_process(COMMAND ${GIT_EXECUTABLE} -C "${CMAKE_SOURCE_DIR}" rev-parse -q --verify "HEAD:external/${NAME}"
                        OUTPUT_VARIABLE _want OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        execute_process(COMMAND ${GIT_EXECUTABLE} -C "${_vibe_main_tree}/external/${NAME}" rev-parse HEAD
                        OUTPUT_VARIABLE _have OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(NOT _want OR "${_want}" STREQUAL "${_have}")
            set(_dir "${_vibe_main_tree}/external/${NAME}")
        endif()
    endif()
    set(${OUT} "${_dir}" PARENT_SCOPE)
endfunction()

# AMD FidelityFX-FSR2 — vendored as a git submodule under
# external/FidelityFX-FSR2 (MIT license; LICENSE.txt preserved). Use as-is
# via the SDK's public API; no port, no clean-room reimplementation.
#
# Phase 2 (build wiring):
#   - DX12 backend disabled; we only need Vulkan.
#   - FSR2's CMakeLists hard-FATAL_ERRORs unless CMAKE_GENERATOR_PLATFORM
#     or CMAKE_EXE_LINKER_FLAGS picks x64/Win32 — set the linker-flag
#     hint temporarily to satisfy that check under Ninja, then restore.
#   - EXCLUDE_FROM_ALL so we only build it when something links to it.
#   - Auto-shader-compilation calls FidelityFX_SC.exe (bundled at
#     external/FidelityFX-FSR2/tools/sc/), which then invokes the
#     glslangValidator next to it — both are in the submodule, no
#     external DXC dependency required for the Vulkan path.
vibe_external(FFX_FSR2_ROOT FidelityFX-FSR2)
if(EXISTS "${FFX_FSR2_ROOT}/src/ffx-fsr2-api/CMakeLists.txt")
    set(FFX_FSR2_API_DX12 OFF CACHE BOOL "" FORCE)
    set(FFX_FSR2_API_VK   ON  CACHE BOOL "" FORCE)
    set(FSR2_BUILD_AS_DLL OFF CACHE BOOL "" FORCE)

    # Satisfy FSR2's platform check (FATAL_ERROR on non-x64) — we use
    # Ninja so CMAKE_GENERATOR_PLATFORM is unset; spoof via linker flag.
    set(_vibe_orig_exe_linker_flags "${CMAKE_EXE_LINKER_FLAGS}")
    if(NOT CMAKE_GENERATOR_PLATFORM)
        set(CMAKE_EXE_LINKER_FLAGS "/machine:x64")
    endif()

    add_subdirectory("${FFX_FSR2_ROOT}/src/ffx-fsr2-api" external/FidelityFX-FSR2/src/ffx-fsr2-api EXCLUDE_FROM_ALL)
    # The upstream project directs Release and Debug libraries into the source
    # tree. Keep concurrent builds independent and a shipping checkout clean.
    foreach(_fsr_target IN ITEMS ffx_fsr2_api_x64 ffx_fsr2_api_vk_x64)
        if(TARGET ${_fsr_target})
            set_target_properties(${_fsr_target} PROPERTIES
                ARCHIVE_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/lib/Release"
                ARCHIVE_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/lib/Debug")
        endif()
    endforeach()
    unset(_fsr_target)

    # Restore — the FSR2 CMake only reads CMAKE_EXE_LINKER_FLAGS at
    # configure-time inside its top-level if() block.
    set(CMAKE_EXE_LINKER_FLAGS "${_vibe_orig_exe_linker_flags}")
else()
    message(STATUS "FidelityFX-FSR2 submodule not present — run "
                   "`git submodule update --init --recursive` to enable.")
endif()

# AMD FSR SDK (FSR 3.1 / FSR 4 upscaling + frame generation) - a submodule at
# external/FidelityFX-SDK, checked out at v2.4.0 (MIT). It ships signed DLLs
# behind a C ABI (Kits/FidelityFX/signedbin): fsr3.cpp loads
# amd_fidelityfx_loader_vk.dll at run time, and that one picks
# amd_fidelityfx_upscaler_vk.dll / amd_fidelityfx_framegeneration_vk.dll.
# We only take the headers and copy the DLLs next to the exe.
# (Until 2026-11-24: v1.1.4, one amd_fidelityfx_vk.dll in PrebuiltSignedDLL/.)
vibe_external(FFX_SDK_ROOT FidelityFX-SDK)      # (without it the game runs with no upscaler, at half the frame rate, and only a log line says so)
set(FFX_SDK_KIT "${FFX_SDK_ROOT}/Kits/FidelityFX")
set(FFX_SDK_DLLS amd_fidelityfx_loader_vk.dll amd_fidelityfx_upscaler_vk.dll amd_fidelityfx_framegeneration_vk.dll)
if(EXISTS "${FFX_SDK_KIT}/signedbin/amd_fidelityfx_loader_vk.dll")
    add_library(ffx_sdk_vk INTERFACE)
    target_include_directories(ffx_sdk_vk INTERFACE
        "${FFX_SDK_KIT}/api/include"
        "${FFX_SDK_KIT}/upscalers/include"
        "${FFX_SDK_KIT}/framegeneration/include")
    message(STATUS "AMD FSR SDK 2.4.0 signed VK DLLs + headers found")
else()
    message(STATUS "FidelityFX SDK not present at external/FidelityFX-SDK — "
                   "FSR3 disabled. Run `git submodule update --init --recursive` "
                   "and check out v2.4.0 in the submodule.")
endif()

# tinyexr enables -Weverything -Werror; clang on Apple Silicon flags
# /usr/local/include via -Wpoison-system-directories. Disable warnings for it.
if(TARGET tinyexr)
    target_compile_options(tinyexr PRIVATE -w)
endif()
if(TARGET miniz)
    target_compile_options(miniz PRIVATE -w)
endif()

# Dear ImGui ships without CMakeLists; build our own target from its sources.
add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)
target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC Vulkan::Vulkan glfw)

# (the game's own files: no advice against the standard library's getenv / fopen - some 9000 lines a build, in which a
#  real warning was not seen - and /Ob3 instead of /Ob2 rather than after it, a warning line for every file)
if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_options(/diagnostics:column)      # (an error with its column: tools/dev/to_system.pl goes by it)
    add_compile_options(/wd4305 /wd4456 /wd4457 /wd4458 /wd4459)     # (a double written into a float; a name that hides another)
    string(REPLACE "/Ob2" "/Ob3" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
endif()

# vibe_core: pure logic with no Vulkan/GLFW deps. Tests link this directly.
add_library(vibe_core STATIC
    src/engine/world_places.cpp
    src/engine/resource.cpp
    src/engine/place_package.cpp
    src/engine/video_play.cpp
    src/engine/paint.cpp
    src/engine/place_fetch.cpp
    src/engine/sector_register.cpp
    src/engine/sector_logic.cpp
    src/engine/sector_check.cpp
    src/engine/world_sources.cpp
    src/engine/race_track.cpp
    src/engine/one_of_each.cpp
    src/engine/track_dress.cpp
    src/npc/npc.cpp
    src/npc/npc_handoff.cpp
    src/npc/npc_village.cpp
    src/npc/community.cpp
    src/npc/town.cpp
    src/npc/daily_life.cpp
    src/npc/lives.cpp
    src/npc/continuity.cpp
    src/npc/housing.cpp
    src/npc/npc_town.cpp
    src/npc/npc_people.cpp
    src/npc/npc_bus_ride.cpp
    src/npc/npc_train_ride.cpp
    src/npc/npc_through.cpp
    src/npc/npc_bus_station.cpp
    src/npc/npc_shop.cpp
    src/npc/football.cpp
    src/npc/npc_beach.cpp
    src/npc/npc_beach_life.cpp
    src/npc/npc_traffic.cpp
    src/npc/npc_posts.cpp
    src/npc/npc_hop.cpp
    src/npc/npc_station.cpp
    src/npc/npc_step.cpp
    src/npc/site_drive.cpp
    src/npc/npc_crowd.cpp
    src/npc/commute.cpp
    src/engine/code_hot_rest.cpp
    src/npc/road_graph.cpp
    src/npc/fire_response.cpp
    src/npc/medic.cpp
    src/npc/quarry.cpp
    src/npc/works.cpp
    src/npc/vehicle_space.cpp
    src/npc/traffic_centre.cpp
    src/npc/crossing.cpp
    src/npc/security.cpp
    src/npc/manoeuvre.cpp
    src/npc/taxi.cpp
    src/npc/jet_body.cpp
    src/npc/jet_pilot.cpp
    src/npc/ground_way.cpp
    src/npc/charter.cpp
    src/npc/cost.cpp
    src/npc/brain.cpp
    src/engine/car_damage.cpp
    src/engine/car_door.cpp
    src/engine/car_deform.cpp
    src/engine/cage_car.cpp
    src/engine/tyre_brush.cpp
    src/engine/car_entry.cpp
    src/engine/flight_model.cpp
    src/engine/air_weapons.cpp
    src/engine/site_store.cpp
    src/engine/globe.cpp
    src/engine/climate.cpp
    src/engine/sector.cpp
    src/engine/region_tile.cpp
    src/engine/region_make.cpp
    src/engine/volcano.cpp
    src/engine/range.cpp
    src/engine/home_mountains.cpp
    src/engine/net/handoff.cpp
    src/game/physics.cpp
    src/game/collision.cpp
    src/game/tri_collision.cpp
    src/game/level.cpp
    src/game/player.cpp
    src/game/climb.cpp
    src/game/mesh_pack.cpp
    src/engine/tex_pack.cpp
    src/engine/tex_format.cpp
    src/engine/tex_stream.cpp
    tools/third_party/bc7enc/bc7enc.cpp
    tools/third_party/bc7enc/bc7decomp.cpp
    tools/third_party/bc7enc/rgbcx.cpp
    src/engine/seg_pack.cpp
    src/engine/packed_mesh.cpp
    src/engine/release_data.cpp
    src/engine/face_morph_data.cpp
    src/engine/mh_people.cpp
    src/engine/face_mix.cpp
    src/engine/body_type.cpp
    src/engine/drape.cpp
    src/engine/sway.cpp
    src/engine/build_fit.cpp
    src/engine/frustum.cpp
    src/engine/gpu_particles.cpp
)
target_include_directories(vibe_core PUBLIC src)
target_compile_definitions(vibe_core PRIVATE VIBE_ASSET_ROOT="${CMAKE_SOURCE_DIR}")      # (a last place to look for a level's file: tests and tools run from the build folder)
target_include_directories(vibe_core PUBLIC tools/third_party/bc7enc)   # (BC7 encoder, and rgbcx for BC1 / BC4 / BC5: engine/tex_format.cpp)
target_link_libraries(vibe_core PUBLIC glm::glm meshoptimizer PRIVATE miniz)
if (WIN32)
    target_link_libraries(vibe_core PRIVATE mfuuid)      # (video_play.cpp: the names of Media Foundation's interfaces; its libraries are taken at run time)
endif()

# vibe_server_core: THE SERVER MODULE (src/server): the world's simulation and its replication. It links
# vibe_core alone - nothing of the engine. The game links it; so does `vibe_server`, a world with no window.
add_library(vibe_server_core STATIC
    src/server/replication.cpp
    src/server/views.cpp
    src/server/server.cpp
    src/server/level.cpp
)
target_link_libraries(vibe_server_core PUBLIC vibe_core)
# Windowless listener, scripted clients and replication benchmarks.
add_executable(vibe_server tools/server/exercise.cpp tools/server/server_main.cpp tools/server/crowd.cpp tools/server/listener.cpp tools/server/traffic_sim.cpp
    src/engine/vk_engine/net/server_world.cpp src/engine/jobs.cpp src/engine/island_traffic.cpp src/engine/bus_line.cpp src/engine/place_traffic.cpp
    src/engine/net/net.cpp src/engine/log.cpp
    src/engine/physics_world.cpp src/engine/thread_prio.cpp src/engine/cpu_prof.cpp
    src/engine/highway.cpp src/engine/terrain.cpp src/engine/trails.cpp src/engine/road.cpp src/engine/road_paint.cpp
    src/engine/road_joins.cpp src/engine/water_course.cpp levels/city/code/city_roads.cpp)
target_include_directories(vibe_server PRIVATE ${enet_SOURCE_DIR}/include ${Vulkan_INCLUDE_DIRS} levels/city/code)
target_compile_definitions(vibe_server PRIVATE VIBE_TERRAIN_CPU_ONLY)
target_link_libraries(vibe_server PRIVATE vibe_server_core Jolt GPUOpen::VulkanMemoryAllocator enet ws2_32 winmm iphlpapi)
# GLM_FORCE_INLINE (every function of the maths library copied into its caller, whatever the compiler thinks): in the animation
# library, and in the ship build. Measured 2026-12-27: an animated person 169 us with it, 196 without; the cars' physics the same
# with and without (0.139 ms a tick) - and a file full of matrices compiles 2 - 12 times slower with it.
if(VIBE_SHIP)
    add_compile_definitions(GLM_FORCE_INLINE)
endif()
target_compile_definitions(vibe_core PUBLIC
    GLM_FORCE_RADIANS
    GLM_FORCE_DEPTH_ZERO_TO_ONE
    GLM_ENABLE_EXPERIMENTAL
    # GLM_FORCE_INTRINSICS intentionally NOT defined — it routes vec
    # construction through SIMD intrinsics that MSVC can't evaluate at
    # constexpr (breaks `static constexpr glm::vec3` in player.h etc.).
    # The scalar path with /arch:AVX2 + /fp:fast gets auto-vectorised
    # by the compiler anyway.
)

# vibe_nav: NAVIGATION (src/nav; docs/ARCHITECTURE.md "Navigation") - navmesh tiles from the walkable world on Recast &
# Detour, moving obstacles (TileCache), cover points, its own thread answering the game's requests. No engine headers:
# the tests and the bake tool link it as the game does.
add_library(vibe_nav STATIC
    src/nav/nav_build.cpp
    src/nav/nav_mesh.cpp
    src/nav/nav_file.cpp
    src/nav/nav_world.cpp
    src/nav/nav_crowd.cpp
    src/nav/fastlz_unit.cpp
)
target_include_directories(vibe_nav PUBLIC src)
# (the layers' compressor: FastLZ, MIT, as it comes with Recast's demo)
target_include_directories(vibe_nav PRIVATE ${recastnavigation_SOURCE_DIR}/RecastDemo/Contrib/fastlz)
target_link_libraries(vibe_nav PUBLIC vibe_core PRIVATE Recast Detour DetourTileCache DetourCrowd)
# Bakes a place package's navmesh tiles into the package (src/nav/nav_file.h): vibe_navbake <package folder> | --all
add_executable(vibe_navbake tools/nav/navbake_main.cpp src/engine/log.cpp)
target_link_libraries(vibe_navbake PRIVATE vibe_nav)

# vibe_anim: character animation (skeleton + clip runtime on ozz, motion matching, layers, IK).
# No Vulkan, no engine headers; tests and the cook tool link it directly.
add_library(vibe_anim STATIC ${VIBE_ANIM_SOURCES})
if(NOT VIBE_SHIP)
    target_compile_definitions(vibe_anim PRIVATE GLM_FORCE_INLINE)
endif()
target_compile_definitions(vibe_anim PRIVATE VIBE_PACKED_ANIMATION)
target_link_libraries(vibe_anim PUBLIC vibe_core PRIVATE ozz_animation ozz_base)

# MotionBricks (docs/animation/motionbricks.md): NVIDIA's released in-between motion model, run through
# motion-bricks.cpp (github.com/localai-org/motion-bricks.cpp, Apache-2.0; licence in third_party/motionbricks_cpp/)
# GGML 1.3 exposes accumulator precision through ggml_prec_set_acc.
# Our one source fix (a missing #include <span> in its src/soma.hpp) is a forced include below, not a patched file.
# CPU only: no second Vulkan device next to the renderer (the test round measured 1 s spikes there).
vibe_dep(mb_ggml
    GIT_REPOSITORY https://github.com/ggml-org/ggml.git
    GIT_TAG v1.3.0
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR do-not-add)          # (only its sources: motion-bricks.cpp adds it itself)
FetchContent_MakeAvailable(mb_ggml)
set(MOTIONBRICKS_GGML_SOURCE_DIR "${mb_ggml_SOURCE_DIR}" CACHE PATH "" FORCE)
set(MOTIONBRICKS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(MOTIONBRICKS_ENABLE_VULKAN OFF CACHE BOOL "" FORCE)
set(MOTIONBRICKS_CPU_ALL_VARIANTS OFF CACHE BOOL "" FORCE)
set(MOTIONBRICKS_ENABLE_PHYSICS OFF CACHE BOOL "" FORCE)
set(MOTIONBRICKS_DOWNLOAD_MODELS OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)            # (GGML's own thread pool, at normal priority)
set(GGML_AVX2 ON CACHE BOOL "" FORCE)               # (the game needs AVX2 + FMA anyway: src/cpu_check.cpp)
set(GGML_FMA ON CACHE BOOL "" FORCE)
set(GGML_F16C ON CACHE BOOL "" FORCE)
vibe_dep(motionbricks_cpp
    GIT_REPOSITORY https://github.com/localai-org/motion-bricks.cpp.git
    GIT_TAG 5d84b64e756c5a5241ee419f0afec4c1ad32c541
    GIT_SUBMODULES ""                  # (its ggml submodule points at the vanished commit: mb_ggml above instead)
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(motionbricks_cpp)
target_compile_definitions(motionbricks_static PRIVATE ggml_mul_mat_set_prec=ggml_prec_set_acc)
if(MSVC)
    target_compile_options(motionbricks_static PRIVATE /FIspan /W0)
    foreach(_t ggml ggml-base ggml-cpu)
        if(TARGET ${_t})
            target_compile_options(${_t} PRIVATE /W0)
        endif()
    endforeach()
endif()
# The game's side: the fixed SOMA <-> canonical table and the base-pose hook live in vibe_anim (no model needed: the
# tests use them); the planner, its worker and the model in vibe_mbricks.
target_sources(vibe_anim PRIVATE src/anim/mbricks_table.cpp src/anim/mbricks_hook.cpp)
add_library(vibe_mbricks STATIC src/anim/mbricks_planner.cpp src/anim/mbricks_model.cpp)
target_link_libraries(vibe_mbricks PUBLIC vibe_anim PRIVATE motionbricks_static)

# Offline half: importers, retargeting, cooking. (2026-12-11) Linked into the game for ONE job: the LaFAN1 cook on the
# player's machine at the first start (src/anim/offline/lafan.h - its licence forbids shipping the cooked result).
add_library(vibe_anim_offline STATIC
    src/anim/offline/bvh.cpp
    src/anim/offline/raw_clip.cpp
    src/anim/offline/sprint_form.cpp     # (2027-01-01: the made sprints given a runner's height and free leg)
    src/anim/offline/retarget.cpp
    src/anim/offline/cook.cpp
    src/anim/offline/motion_build.cpp
    src/anim/offline/beat_loop.cpp
    src/anim/offline/lafan.cpp
    src/anim/offline/bandai.cpp          # (2026-12-12: the clean locomotion backbone, cooked into soldier.qanim by vibe_animcook --backbone)
    src/anim/offline/strafe_set.cpp      # (2026-12-13: the strafe set, cooked into soldier.qanim by vibe_animcook --strafe)
)
target_link_libraries(vibe_anim_offline PUBLIC vibe_anim PRIVATE ozz_animation_offline ozz_animation ozz_base miniz)

# The clothes of the coarser levels of a person made of the finest (tools/character/finish_clothes.sh runs it).
add_executable(vibe_thin_clothes EXCLUDE_FROM_ALL tools/character/thin_clothes.cpp)
target_link_libraries(vibe_thin_clothes PRIVATE meshoptimizer)
add_executable(vibe_animcook tools/anim/cook_main.cpp)
target_link_libraries(vibe_animcook PRIVATE vibe_anim_offline)

# What animation costs for 1 .. 1000 characters on this machine (docs/animation/performance.md).
add_executable(vibe_animbench tools/anim/bench_main.cpp)
target_link_libraries(vibe_animbench PRIVATE vibe_anim)
target_include_directories(vibe_animbench PRIVATE ${stb_SOURCE_DIR})   # (stb_image_write: the contact sheet)
# Sample the final game skeleton for the optional offline finger and prop tools.
add_executable(vibe_hand_source EXCLUDE_FROM_ALL tools/anim/hand_source.cpp)
target_link_libraries(vibe_hand_source PRIVATE vibe_anim)
# Is the gait upright? The capture against its retarget and the controller's posture, in numbers and stick figures
# (tools/anim/gait_main.cpp; docs/animation/lafan.md "Posture").
add_executable(vibe_animgait tools/anim/gait_main.cpp)
target_link_libraries(vibe_animgait PRIVATE vibe_anim_offline)
target_include_directories(vibe_animgait PRIVATE ${stb_SOURCE_DIR})
# The aim pose grid without the game: the skeleton for the Blender script, numbers and stick figures of the nine aims
# (tools/anim/aimgrid_main.cpp; docs/animation/aim_grid.md).
add_executable(vibe_animaimgrid tools/anim/aimgrid_main.cpp)
target_link_libraries(vibe_animaimgrid PRIVATE vibe_anim)
target_include_directories(vibe_animaimgrid PRIVATE ${stb_SOURCE_DIR})
# Are the bones where the body is? Every body against its own skeleton (tools/anim/skel_audit_main.cpp).
add_executable(vibe_skelaudit tools/anim/skel_audit_main.cpp)
target_link_libraries(vibe_skelaudit PRIVATE vibe_anim)
target_include_directories(vibe_skelaudit PRIVATE ${stb_SOURCE_DIR})

# Release packing (tools/release/stage.sh): textures to BC7 .vtex (src/engine/tex_pack.h, the
# encoder is tools/third_party/bc7enc, MIT), .mesh text to .pmesh (src/game/mesh_pack.h).
add_executable(vibe_texpack tools/texpack/texpack_main.cpp)   # (bc7enc comes with vibe_core)
target_include_directories(vibe_texpack PRIVATE tools/third_party/bc7enc ${stb_SOURCE_DIR})
target_link_libraries(vibe_texpack PRIVATE vibe_core)
add_executable(vibe_meshpack tools/texpack/meshpack_main.cpp)
target_link_libraries(vibe_meshpack PRIVATE vibe_core)
# A place package's far stand-in, made when the package is made (engine/far_model.h; docs/ARCHITECTURE.md "Places as
# data"): vibe_placepack <package folder> [--far <metres>].
add_executable(vibe_placepack tools/place_pkg/placepack_main.cpp src/engine/far_model.cpp src/engine/mesh_lod.cpp src/engine/log.cpp)
target_include_directories(vibe_placepack PRIVATE src)
target_link_libraries(vibe_placepack PRIVATE vibe_core meshoptimizer Vulkan::Vulkan GPUOpen::VulkanMemoryAllocator)

# Jets rendered offline through the game's sound chain, to WAVs and numbers (src/engine/jet_synth.h,
# jet_roar.h; docs/ARCHITECTURE.md "Jets heard from afar"): vibe_jetsound <out dir> [<assets/sounds>].
add_executable(vibe_jetsound tools/sound/jetsound_main.cpp)
target_include_directories(vibe_jetsound PRIVATE src ${miniaudio_SOURCE_DIR})
target_link_libraries(vibe_jetsound PRIVATE glm::glm)

# vibe_live_engine: an engine simulated while it is heard (src/engine/live_engine.h), for the
# car the player drives. It wraps an open-source engine simulator (MIT) that is NOT part of this
# repository: a checkout with its core built as static libraries (its vibe/build.bat) is looked
# for next to this one. Not found, or not a Release build (the libraries are Release): the class
# is a stub and every engine plays its recorded loops.
set(VIBE_ENGINE_SIM_DIR "${CMAKE_SOURCE_DIR}/../engine-sim" CACHE PATH "engine simulator checkout (optional)")
add_library(vibe_live_engine STATIC src/engine/live_engine.cpp)
target_include_directories(vibe_live_engine PRIVATE src)
if(MSVC AND CMAKE_BUILD_TYPE STREQUAL "Release" AND EXISTS "${VIBE_ENGINE_SIM_DIR}/vbuild/engine_sim_script.lib")
    set(_es "${VIBE_ENGINE_SIM_DIR}")
    target_compile_definitions(vibe_live_engine PRIVATE VIBE_LIVE_ENGINE ATG_ENGINE_SIM_PIRANHA_ENABLED NOMINMAX _USE_MATH_DEFINES)
    target_include_directories(vibe_live_engine PRIVATE ${_es} ${_es}/dependencies/submodules ${_es}/include
        ${_es}/dependencies/submodules/simple-2d-constraint-solver/include
        ${_es}/dependencies/submodules/piranha/include ${_es}/dependencies/submodules/piranha/dependencies/libraries/flex/include
        ${_es}/vbuild)
    set_target_properties(vibe_live_engine PROPERTIES CXX_STANDARD 17)
    target_link_libraries(vibe_live_engine PUBLIC ${_es}/vbuild/engine_sim_script.lib ${_es}/vbuild/engine_sim_core.lib
        ${_es}/vbuild/piranha.lib ${_es}/vbuild/scs.lib)
    message(STATUS "Live engines: simulator found at ${_es}")
else()
    message(STATUS "Live engines: simulator not found (engines play their loops)")
endif()

# OMMLOD needs wedge-aware collapse records from the reference fork. Keep
# that translation unit private. The rest of the game uses stock meshoptimizer,
# which also supplies the unchanged meshopt_generatePositionRemap API.
add_library(vibe_ommlod STATIC
    third_party/ommlod/ommlod_skeleton.cpp
    third_party/ommlod/ommlod_simplifier.cpp
    third_party/ommlod/meshoptimizer/simplifier.cpp
)
target_include_directories(vibe_ommlod PRIVATE third_party/ommlod/meshoptimizer)
target_compile_definitions(vibe_ommlod PRIVATE
    MESHOPTIMIZER_NO_WRAPPERS meshopt=forest_meshopt meshopt_Allocator=forest_meshopt_Allocator)
foreach(_func IN ITEMS simplifyEdge simplify simplifyWithAttributes simplifyWithUpdate
                       simplifyWithRecord simplifySloppy simplifyPrune simplifyPoints simplifyScale)
    target_compile_definitions(vibe_ommlod PRIVATE meshopt_${_func}=forest_meshopt_${_func})
endforeach()
target_link_libraries(vibe_ommlod PRIVATE meshoptimizer)

# vibe_engine: rendering, windowing, Vulkan. Depends on vibe_core.
add_library(vibe_engine STATIC
    src/engine/window.cpp
    src/engine/vk_initializers.cpp
    src/engine/vk_engine.cpp
    src/game/showcase_process.cpp
    src/engine/vk_engine/core/game_loop.cpp
    src/engine/vk_engine/game_loop_test.cpp
    src/engine/vk_engine/core/private_state.cpp
    src/engine/vk_engine/terrain/terrain_patches.cpp
    src/engine/vk_engine/terrain/terrain_bake.cpp
    src/engine/vk_engine/render/ground_sun.cpp
    src/engine/vk_engine/render/far_object_shadow.cpp
    src/engine/vk_engine/terrain/kit_atlas.cpp
    src/engine/vk_engine/terrain/ground_fx.cpp
    src/engine/vk_engine/terrain/regions.cpp
    src/engine/vk_engine/terrain/ground_shapes.cpp
    src/engine/vk_engine/terrain/trails_gpu.cpp
    src/engine/vk_engine/terrain/fine_ground.cpp
    src/engine/vk_engine/places/sites.cpp
    src/engine/vk_engine/places/sectors.cpp
    src/engine/vk_engine/places/far_sectors.cpp
    src/engine/vk_engine/places/sector_events.cpp
    src/engine/vk_engine/places/place_sounds.cpp
    src/engine/vk_engine/places/sector_people.cpp
    src/engine/vk_engine/places/train_walk.cpp
    src/engine/vk_engine/places/charter_world.cpp
    src/engine/vk_engine/places/charter_draw.cpp
    src/engine/vk_engine/places/charter_field.cpp
    src/engine/vk_engine/places/through_traffic.cpp
    src/engine/vk_engine/places/highway_field.cpp
    src/engine/vk_engine/render/light_port.cpp
    src/engine/vk_engine/render/lights.cpp
    src/engine/vk_engine/places/highway_furniture.cpp
    src/engine/vk_engine/render/light_vis.cpp
    src/engine/vk_engine/render/lamp_denoise.cpp
    src/engine/vk_engine/render/refl_denoise.cpp
    src/engine/vk_engine/render/refl_trace.cpp
    src/engine/vk_engine/places/roadside_break.cpp
    src/engine/vk_engine/places/tyre_walls.cpp
    src/engine/vk_engine/places/lane_edge.cpp
    src/engine/vk_engine/nature/rock_formations.cpp
    src/engine/vk_engine/nature/rock_formations_gpu.cpp
    src/engine/vk_engine/nature/rock_plants.cpp
    src/engine/vk_engine/nature/rock_flats.cpp
    src/engine/vk_engine/places/shop_goods.cpp
    src/engine/vk_engine/places/garden_world.cpp
    src/engine/vk_engine/nature/rock_cliffs.cpp
    src/engine/vk_engine/nature/rock_sandstone.cpp
    src/engine/vk_engine/nature/rock_fall.cpp
    src/engine/vk_engine/nature/rock_bake.cpp
    src/engine/vk_engine/nature/rock_scans.cpp
    src/engine/vk_engine/nature/sea_rocks.cpp
    src/engine/vk_engine/water/river_stream.cpp
    src/engine/vk_engine/jeep.cpp
    src/engine/vk_engine/vehicles/car_stream.cpp
    src/engine/vk_engine/vehicles/car_models.cpp
    src/engine/vk_engine/vehicles/car_ground.cpp
    src/engine/vk_engine/vehicles/car_view.cpp
    src/engine/vk_engine/vehicles/car_lights_fx.cpp
    src/engine/vk_engine/vehicles/car_audio.cpp
    src/engine/vk_engine/vehicles/car_horn.cpp
    src/engine/vk_engine/vehicles/car_net.cpp
    src/engine/vk_engine/vehicles/car_seats.cpp
    src/engine/vk_engine/vehicles/car_colliders.cpp
    src/engine/vk_engine/vehicles/car_taking.cpp
    src/engine/vk_engine/vehicles/traffic_cars.cpp
    src/engine/vk_engine/vehicles/car_crash.cpp
    src/engine/vk_engine/vehicles/film_stunts.cpp
    src/engine/vk_engine/vehicles/police_cars.cpp
    src/engine/vk_engine/car_damage.cpp
    src/engine/vk_engine/core/live_world.cpp
    src/engine/vk_engine/car_shot.cpp
    src/engine/vk_engine/car_crashfx.cpp
    src/engine/vk_engine/car_hits.cpp
    src/engine/vk_engine/car_lamps.cpp
    src/engine/vk_engine/car_entry.cpp
    src/engine/vk_engine/sound_env.cpp
    src/engine/vk_engine/core/gfx_quality.cpp
    src/engine/vk_engine/core/tex_stream_gpu.cpp
    src/engine/vk_engine/places/bridges.cpp
    src/engine/vk_engine/core/mem_log.cpp
    src/engine/vk_engine/render/frame.cpp
    src/engine/video_rec.cpp
    src/engine/vk_engine/places/live_screens.cpp
    src/engine/vk_engine/render/frame_upload.cpp
    src/engine/frame_pacer.cpp
    src/engine/vk_engine/render/rr_guides.cpp
    src/engine/vk_engine/loader_screen.cpp
    src/engine/vk_engine/loader_early.cpp
    src/engine/vk_engine/core/pipelines_setup.cpp
    src/engine/vk_engine/core/helpers.cpp
    src/engine/vk_engine/core/settings.cpp
    src/engine/vk_engine/core/descriptors.cpp
    src/engine/vk_engine/render/rt.cpp
    src/engine/vk_engine/render/rt_setup.cpp
    src/engine/vk_engine/places/castle_mesh.cpp
    src/engine/vk_engine/places/landmarks.cpp
    src/engine/vk_engine/fx.cpp
    src/engine/vk_engine/render/lens_fx.cpp
    src/engine/vk_engine/places/weather_shelter.cpp
    src/engine/vk_engine/render/glass.cpp
    src/engine/vk_engine/render/skin_blur.cpp
    src/engine/vk_engine/player/tps.cpp
    src/engine/vk_engine/player/peek.cpp
    src/engine/vk_engine/player/mbricks_player.cpp
    src/engine/vk_engine/player/walk_course.cpp
    src/engine/vk_engine/player/lafan_prep.cpp
    src/engine/vk_engine/player/seat_body.cpp
    src/engine/vk_engine/player/animlab.cpp
    src/engine/vk_engine/nature/vegetation.cpp
    src/engine/vk_engine/nature/tree_shadows.cpp
    src/engine/vk_engine/nature/veg_impostor.cpp
    src/engine/vk_engine/render/clutter_shadow.cpp
    src/engine/vk_engine/vehicles/aa.cpp
    src/engine/vk_engine/places/charts.cpp
    src/engine/vk_engine/places/paved_colliders.cpp
    src/engine/vk_engine/vehicles/town_bus.cpp
    src/engine/vk_engine/places/signals.cpp
    src/engine/vk_engine/places/crossings.cpp
    src/engine/vk_engine/places/gates.cpp
    src/engine/vk_engine/people/sharks.cpp
    src/engine/vk_engine/people/megalodon_fx.cpp
    src/engine/vk_engine/people/wildlife.cpp
    src/engine/vk_engine/people/cast_lineup.cpp
    src/engine/vk_engine/people/stances.cpp
    src/engine/vk_engine/people/face_morph.cpp
    src/engine/vk_engine/places/doors.cpp
    src/engine/vk_engine/film_view.cpp
    src/engine/vk_engine/people/hiker_gear.cpp
    src/engine/vk_engine/render/post.cpp
    src/engine/vk_engine/render/post_fx.cpp
    src/engine/vk_engine/render/atmosphere.cpp
    src/engine/vk_engine/render/radiance_cache.cpp
    src/engine/vk_engine/terrain/craters.cpp
    src/engine/vk_engine/people/security_world.cpp
    src/engine/vk_engine/people/wanted_world.cpp
    src/engine/vk_engine/people/custody_world.cpp
    src/engine/vk_engine/people/police_voice.cpp
    src/engine/vk_engine/people/nav_glue.cpp
    src/engine/vk_engine/people/taxi_world.cpp
    src/engine/vk_engine/people/hold_on.cpp
    src/engine/vk_engine/people/arrest_world.cpp
    src/engine/vk_engine/people/seat_back.cpp
    src/engine/vk_engine/player/stair_steps.cpp
    src/engine/vk_engine/terrain/blast_dirt.cpp
    src/engine/vk_engine/water/water_fx.cpp
    src/engine/vk_engine/render/environment.cpp
    src/engine/vk_engine/render/sun_horizon.cpp
    src/engine/vk_engine/nature/veg_zones.cpp
    src/engine/vk_engine/nature/veg_stream.cpp
    src/engine/vk_engine/core/wm_cache.cpp
    src/engine/vk_engine/terrain/grass_trail.cpp
    src/engine/vk_engine/terrain/snow_feet.cpp
    src/engine/vk_engine/terrain/wind_fluid.cpp
    src/engine/vk_engine/water/water_sim.cpp
    src/engine/vk_engine/water/water_solver.cpp
    src/engine/vk_engine/gpu_particles_gpu.cpp
    src/engine/vk_engine/car_smoke.cpp
    src/engine/vk_engine/vehicles/pebbles.cpp
    src/engine/vk_engine/places/join_shots.cpp
    src/engine/vk_engine/smoke_volume.cpp
    src/engine/vk_engine/smoke_tracers.cpp
    src/engine/vk_engine/render/blood_fluid_gpu.cpp
    src/engine/vk_engine/water/water_spray.cpp
    src/engine/vk_engine/water/water_wet.cpp
    src/engine/vk_engine/water/water_grid.cpp
    src/engine/vk_engine/water/terrain_water_pass.cpp
    src/engine/vk_engine/water/water_mirror.cpp
    src/engine/vk_engine/render/ssdm.cpp
    src/engine/vk_engine/player/flashlight.cpp
    src/engine/vk_engine/player/sleep.cpp
    src/engine/vk_engine/player/seat.cpp
    src/engine/vk_engine/player/swimming.cpp
    src/engine/vk_engine/player/aim_assist.cpp
    src/engine/vk_engine/player_body.cpp
    src/engine/vk_engine/people/ragdoll.cpp
    src/engine/vk_engine/people/gore.cpp
    src/engine/vk_engine/render/body_rt.cpp
    src/engine/vk_engine/render/gun_rt.cpp
    src/engine/net/net.cpp
    src/engine/cluster_lod.cpp
    src/engine/mesh_lod.cpp
    src/engine/skin_lod.cpp
    src/engine/cloth_lines.cpp
    src/engine/hair_line.cpp
    src/engine/kit_fit.cpp
    src/engine/chunk_store.cpp
    src/engine/far_model.cpp
    src/engine/vk_engine/render/cluster_draw.cpp
    src/engine/vk_engine/render/mesh_part_cull.cpp
    src/engine/vk_engine/render/part_blas.cpp
    src/engine/vk_engine/render/gpu_decals.cpp
    src/engine/vk_engine/render/paint.cpp
    src/engine/vk_engine/core/prim_stats.cpp
    src/engine/vk_engine/render/part_impostor.cpp
    src/engine/vk_engine/places/objects.cpp
    src/engine/vk_engine/render/chr_occl.cpp
    src/engine/vk_engine/nature/plant_gpu.cpp
    src/engine/vk_engine/net/multiplayer.cpp
    src/engine/vk_engine/net/net_audit.cpp
    src/engine/vk_engine/net/server_world.cpp
    src/engine/vk_engine/npc_world.cpp
    src/engine/island_traffic.cpp
    src/engine/bus_line.cpp
    src/engine/place_traffic.cpp
    src/engine/vk_engine/people/medic_world.cpp
    src/engine/vk_engine/people/people_caps.cpp
    src/engine/vk_engine/people/limb_guard.cpp
    src/engine/vk_engine/people/sway_people.cpp
    src/engine/vk_engine/people/vehicle_space_world.cpp
    src/engine/vk_engine/places/works_depot.cpp
    src/engine/vk_engine/places/power_lines.cpp
    src/engine/vk_engine/places/place_materials.cpp
    src/engine/vk_engine/places/trail_things.cpp
    src/engine/vk_engine/places/camp_fire.cpp
    src/engine/vk_engine/places/fireflies.cpp
    src/engine/vk_engine/places/ducks.cpp
    src/engine/vk_engine/places/place_packages.cpp
    src/engine/vk_engine/player/wallet.cpp
    src/engine/systems.cpp
    src/engine/level_code.cpp
    src/engine/level_swap.cpp
    src/engine/vk_engine/people/talk.cpp
    src/engine/vk_engine/story/story_atlas.cpp
    src/engine/vk_engine/people/face_mix.cpp
    src/engine/vk_engine/people/drape_people.cpp
    src/engine/vk_engine/people/works_world.cpp
    src/engine/vk_engine/places/residential.cpp
    src/engine/vk_engine/places/tier_pool.cpp
    src/engine/vk_engine/places/package_stream.cpp
    src/engine/vk_engine/places/buried.cpp
    src/engine/vk_engine/places/tunnels.cpp
    src/engine/vk_engine/people/npc_hits.cpp
    src/engine/vk_engine/ui/ui_gamehud.cpp
    src/engine/cpu_prof.cpp
    src/engine/jobs.cpp
    src/engine/thread_prio.cpp
    src/engine/vk_engine/render/dlss.cpp
    src/engine/vk_engine/render/bloom.cpp
    src/engine/vk_engine/render/taa.cpp
    src/engine/vk_engine/render/fsr2.cpp
    src/engine/vk_engine/render/fsr3.cpp
    src/engine/vk_engine/render/restir.cpp
    src/engine/vk_engine/render/sun_shadow.cpp
    src/engine/vk_engine/player/combat.cpp
    src/engine/vk_engine/player/gun_audio.cpp
    src/engine/vk_engine/player/gun_fx.cpp
    src/engine/vk_engine/core/screenshot.cpp
    src/engine/vk_engine/core/setup.cpp
    src/engine/vk_engine/render/svgf.cpp
    src/engine/vk_engine/places/voxel.cpp
    src/engine/vk_engine/places/world.cpp
    src/engine/vk_engine/render/world_render.cpp
    src/engine/vk_engine/places/world_textures.cpp
    src/engine/vk_engine/terrain/terrain_edit.cpp
    src/engine/vk_engine/render/terrain_shadow_bake.cpp
    src/engine/vk_engine/terrain/height_maps.cpp
    src/engine/vk_engine/terrain/terrain_textures.cpp
    src/engine/vk_engine/terrain/noise_table.cpp
    src/engine/vk_engine/terrain/land_map.cpp
    src/engine/vk_engine/places/props.cpp
    src/engine/vk_engine/vehicles/spacejets.cpp
    src/engine/vk_engine/vehicles/pilot.cpp
    src/engine/vk_engine/vehicles/speedboat.cpp
    src/engine/vk_engine/places/outdoor.cpp
    src/engine/vk_engine/places/insects.cpp
    src/engine/vk_engine/vehicles/air_combat.cpp
    src/engine/vk_engine/render/deferred_lighting.cpp
    src/engine/voxel/voxel_world.cpp
    src/engine/vk_engine/ui/ui_setup.cpp
    src/engine/vk_engine/ui/ui_textures.cpp
    src/engine/vk_engine/ui/ui_hud.cpp
    src/engine/vk_engine/ui/ui_menu.cpp
    src/engine/vk_engine/ui/ui_pause.cpp
    src/engine/vk_engine/ui/ui_map.cpp
    src/engine/vk_pipelines.cpp
    src/engine/shader_hot.cpp
    src/engine/code_hot.cpp
    src/engine/mesh.cpp
    src/engine/gltf_loader.cpp
    src/engine/skybox.cpp
    src/engine/texture.cpp
    src/engine/tex_cache.cpp
    src/engine/physics_world.cpp
    src/engine/vma_impl.cpp
    src/engine/log.cpp
    src/engine/crash_handler.cpp
    src/engine/big_alloc_log.cpp
    src/engine/audio.cpp
    src/engine/town_voice.cpp
    src/engine/world_sound.cpp
    src/engine/jingle.cpp
    src/engine/terrain.cpp
    src/engine/settlements.cpp
    src/engine/settlement_people.cpp
    src/engine/sector_roads.cpp
    src/engine/sector_roads_make.cpp
    src/engine/sector_link.cpp
    src/engine/sector_scenery.cpp
    src/engine/sector_roads_beside.cpp
    src/engine/cut_roads.cpp
    src/engine/sector_tunnel.cpp
    src/engine/sector_tunnel_kit.cpp
    src/engine/sector_tunnel_portal.cpp
    src/engine/sector_bridge.cpp
    src/engine/sector_tunnel_tube.cpp
    src/engine/sector_tunnel_fine.cpp
    src/engine/mountain_way.cpp
    src/engine/sector_card.cpp
    src/engine/far_window.cpp
    src/engine/trails.cpp
    src/engine/water_course.cpp
    src/engine/terrain_clod.cpp
    src/engine/grass.cpp
    src/engine/scatter.cpp
    src/engine/rock_plants.cpp
    src/engine/road.cpp
    src/engine/highway.cpp
    src/engine/road_paint.cpp
    src/engine/junction_check.cpp
    src/engine/road_joins.cpp
    src/engine/eztree.cpp
    src/engine/tree_roots.cpp
    src/engine/garden.cpp
    src/engine/world_props.cpp
    src/engine/aa_vehicle.cpp
    src/engine/rocket_sim.cpp
)
target_include_directories(vibe_engine PUBLIC src)
target_include_directories(vibe_engine PRIVATE
    ${stb_SOURCE_DIR}
    ${miniaudio_SOURCE_DIR}
    ${fastnoiselite_SOURCE_DIR}/Cpp)
target_link_libraries(vibe_engine PUBLIC
    vibe_core
    vibe_nav
    vibe_server_core
    vibe_live_engine
    vibe_anim
    vibe_mbricks
    vibe_anim_offline
    Vulkan::Vulkan
    glfw
    vk-bootstrap::vk-bootstrap
    GPUOpen::VulkanMemoryAllocator
    Jolt
    imgui
    tinyexr
    vibe_gltf
    enet
    meshoptimizer
    vibe_ommlod
    ws2_32
    winmm
    iphlpapi
)
target_include_directories(vibe_engine PRIVATE ${enet_SOURCE_DIR}/include)
target_include_directories(vibe_engine PRIVATE ${meshoptimizer_SOURCE_DIR}/demo)   # clusterlod.h

# FSR2 — link only if the submodule was processed above.
if(TARGET ffx_fsr2_api_x64)
    target_link_libraries(vibe_engine PUBLIC ffx_fsr2_api_x64)
    target_include_directories(vibe_engine PRIVATE
        ${FFX_FSR2_ROOT}/src/ffx-fsr2-api)
    target_compile_definitions(vibe_engine PUBLIC VIBE_HAVE_FSR2=1)
endif()
if(TARGET ffx_fsr2_api_vk_x64)
    target_link_libraries(vibe_engine PUBLIC ffx_fsr2_api_vk_x64)
endif()
if(TARGET ffx_sdk_vk)
    # Runtime LoadLibrary path — the SDK's headers hardcode FFX_API_ENTRY
    # as __declspec(dllexport), so static linkage to the import lib
    # produces NULL function pointers in the consumer. AMD's recommended
    # consumer integration is ffx_api_loader.h + GetProcAddress at
    # runtime. So we DON'T link the .lib here, only pull in the headers
    # and rely on the staged DLL alongside the exe.
    target_include_directories(vibe_engine PUBLIC
        $<TARGET_PROPERTY:ffx_sdk_vk,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(vibe_engine PUBLIC VIBE_HAVE_FSR3=1)
    # Compile fsr3.cpp with /EHa so __try/__except can catch hardware
    # AVs (NULL function calls, bad ptr derefs) coming back from the
    # SDK DLL. /EHsc (the project default) only catches synchronous
    # C++ exceptions and would let the SDK's AVs kill the process
    # before our SEH handler can flip the fatal flag.
    set_source_files_properties(src/engine/vk_engine/render/fsr3.cpp
        PROPERTIES COMPILE_FLAGS "/EHa")
endif()
# NVIDIA Streamline (DLSS SR / DLAA) - downloaded by scripts/fetch_streamline.ps1
# into external/streamline (not committed: ~280 MB). Manual-hooking
# integration: we link sl.interposer.lib only for the sl* API; it comes
# AFTER vulkan-1.lib on the link line, so every vk* call still resolves
# to the regular Vulkan loader.
vibe_external(SL_ROOT streamline)
if(WIN32 AND EXISTS "${SL_ROOT}/lib/x64/sl.interposer.lib")
    target_include_directories(vibe_engine PUBLIC "${SL_ROOT}/include")
    target_compile_definitions(vibe_engine PUBLIC VIBE_HAVE_STREAMLINE=1)
    # vulkan-1.lib again right before the interposer: libraries linked
    # after the first vulkan-1.lib (the FSR2 Vulkan backend) would otherwise
    # resolve vk* imports to sl.interposer.dll's stubs, which crash when
    # Streamline is not initialised (non-NVIDIA GPUs).
    # (CMake de-duplicates the same path, hence a renamed copy.)
    configure_file("${Vulkan_LIBRARY}" "${CMAKE_BINARY_DIR}/vulkan-1-before-sl.lib" COPYONLY)
    target_link_libraries(vibe_engine PUBLIC "${CMAKE_BINARY_DIR}/vulkan-1-before-sl.lib" "${SL_ROOT}/lib/x64/sl.interposer.lib")
    set(VIBE_HAVE_SL ON)
    message(STATUS "NVIDIA Streamline SDK found - DLSS available (fsr_backend = 2)")
else()
    message(STATUS "NVIDIA Streamline SDK not present (run scripts/fetch_streamline.ps1) - DLSS disabled")
endif()
if(WIN32)
    target_compile_definitions(vibe_engine PUBLIC VK_USE_PLATFORM_WIN32_KHR NOMINMAX)
elseif(APPLE)
    target_compile_definitions(vibe_engine PUBLIC VK_USE_PLATFORM_METAL_EXT)
elseif(UNIX)
    target_compile_definitions(vibe_engine PUBLIC VK_USE_PLATFORM_XLIB_KHR)
endif()

add_executable(vibe src/main.cpp
    src/gpu_yield.cpp src/cpu_check.cpp)
# (the list of the linker's names beside the exe: the code hot reload finds the running game's functions in it, engine/code_hot.h)
if(MSVC AND NOT VIBE_SHIP AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    target_link_options(vibe PRIVATE "$<$<CONFIG:Release>:/MAP>")
    set_source_files_properties(src/engine/code_hot.cpp PROPERTIES COMPILE_DEFINITIONS VIBE_CODE_HOT)
endif()
# The road network found once and written as data (engine/highway_bake.h): vibe_roadbake [--check]. It links the
# engine for the game's own builder and the land under it - the same objects the game runs, so its search is the game's.
# (levels/city/code/city_roads.cpp: where the city's main roads run - the game has it out of city.dll, the tools link it)
add_executable(vibe_roadbake tools/roads/roadbake_main.cpp levels/city/code/city_roads.cpp)
target_link_libraries(vibe_roadbake PRIVATE vibe_engine)
target_include_directories(vibe_roadbake PRIVATE ${stb_SOURCE_DIR} levels/city/code)      # (stb_image_write: --picture)
add_executable(vibe_forest_lod EXCLUDE_FROM_ALL tools/perf/forest_lod.cpp)
target_link_libraries(vibe_forest_lod PRIVATE vibe_engine)
# The places that were built in code at start-up, written once as place packages (tools/place_pkg/author_main.cpp;
# docs/ARCHITECTURE.md "Step P"): vibe_placeauthor [<place> ..]. It links the engine for the same reason: the game's own
# roads and land are what those places are fitted to.
# For who hosts a sector of the planet: where, a sector to begin with, the check, a server to try it (docs/systems/hosting-a-sector.md).
add_executable(vibe_sectors tools/planet/sectors_main.cpp levels/city/code/city_roads.cpp)
target_link_libraries(vibe_sectors PRIVATE vibe_engine)
target_include_directories(vibe_sectors PRIVATE ${stb_SOURCE_DIR} levels/city/code)      # (stb_image: `ground` reads a picture)
if(WIN32)
    target_link_libraries(vibe_sectors PRIVATE ws2_32)
endif()

add_executable(vibe_placeauthor tools/place_pkg/author_main.cpp levels/city/code/city_roads.cpp)
target_include_directories(vibe_placeauthor PRIVATE levels/city/code)
target_link_libraries(vibe_placeauthor PRIVATE vibe_engine)
# cpu_check.cpp runs before anything else and must itself run on any x64 CPU: no AVX2, no whole-program pass.
if(MSVC)
    set_source_files_properties(src/cpu_check.cpp PROPERTIES COMPILE_OPTIONS "/arch:SSE2;/GL-" SKIP_PRECOMPILE_HEADERS ON)
endif()
target_link_libraries(vibe PRIVATE vibe_engine)

# Stage the FSR3 DLL next to vibe.exe so it loads at process start.
# Must be on the exe target (not vibe_engine, which is a static lib —
# its POST_BUILD doesn't carry over to the exe's output dir).
if(TARGET ffx_sdk_vk)
    foreach(dll ${FFX_SDK_DLLS})
        add_custom_command(TARGET vibe POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${FFX_SDK_KIT}/signedbin/${dll}" "$<TARGET_FILE_DIR:vibe>/${dll}"
            COMMENT "Staging ${dll} (AMD FSR SDK)")
    endforeach()
endif()
if(VIBE_HAVE_SL)
    foreach(dll sl.interposer.dll sl.common.dll sl.dlss.dll nvngx_dlss.dll sl.dlss_d.dll nvngx_dlssd.dll NvLowLatencyVk.dll
                sl.dlss_g.dll nvngx_dlssg.dll sl.reflex.dll sl.pcl.dll)
        add_custom_command(TARGET vibe POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${SL_ROOT}/bin/x64/${dll}" "$<TARGET_FILE_DIR:vibe>/${dll}"
            COMMENT "Staging ${dll} (Streamline / DLSS)")
    endforeach()
endif()
target_compile_definitions(vibe_engine PRIVATE
    VIBE_SHADER_DIR="shaders"
)

# --- Reversed depth (shaders/depth_conv.glsl; docs/ARCHITECTURE.md "Reversed depth") ---
include(tools/cmake/shaders.cmake)

enable_testing()
add_subdirectory(tests)

# --- Optimise per module in the dev build (docs/ARCHITECTURE.md "Build speed") ---
# The optimiser is most of what a compile costs (vk_engine/core/settings.cpp: 25 s with it, 3 s without). The
# files of VIBE_ENGINE_COLD run once at start-up or a few times a frame on a handful of items - set-up,
# pipelines, menus, settings, logs - and are compiled WITHOUT the optimiser in the DEV build (VIBE_COLD_FLAGS;
# inlining of `inline` functions stays on, so the maths library's one-liners do not become calls).
# Everything else - and every file not named here - keeps /O2 /Ob3. The SHIP build optimises every file.
#   The list is short on purpose. Measured 2026-12-03: the WHOLE engine cold is a 2.5 times cheaper build
#   (483 against 1186 CPU-seconds) and a ten times slower game (50 ms a frame against 5.3 at the station).
#   A file goes on the list only when it holds no code that runs per vertex / instance / agent / texel or
#   in a per-frame job, and `[cpu] avg frame` (a run with VIBE_PROF_ALWAYS=1) is the same with it there.
option(VIBE_DEV_COLD "Dev build: the engine's set-up files without the optimiser (ship: never)" ON)
set(VIBE_COLD_FLAGS /Od /Ob1 CACHE STRING "How a cold file is compiled in the dev build")
set(VIBE_ENGINE_COLD
    src/engine/vk_engine/core/settings.cpp
    src/engine/vk_engine/core/pipelines_setup.cpp
    src/engine/vk_engine/core/setup.cpp
    src/engine/vk_engine/core/gfx_quality.cpp
    src/engine/vk_engine/core/private_state.cpp
    src/engine/vk_engine/ui/ui_menu.cpp
    src/engine/vk_engine/ui/ui_pause.cpp
    src/engine/vk_engine/ui/ui_setup.cpp
    src/engine/vk_engine/loader_screen.cpp
    src/engine/vk_engine/loader_early.cpp
    src/engine/vk_engine/core/screenshot.cpp
    src/engine/vk_engine/core/mem_log.cpp
    src/engine/vk_engine/game_loop_test.cpp
    src/engine/shader_hot.cpp
    src/engine/vk_pipelines.cpp
    src/engine/crash_handler.cpp
    src/engine/big_alloc_log.cpp
    src/engine/window.cpp
)
set(VIBE_NO_PCH src/engine/vk_engine/render/fsr3.cpp)      # (compiled with other switches than the rest: /EHa)
if(MSVC AND VIBE_DEV_COLD AND NOT VIBE_SHIP AND CMAKE_BUILD_TYPE STREQUAL "Release")
    get_target_property(_vibe_engine_all vibe_engine SOURCES)
    foreach(_f ${VIBE_ENGINE_COLD})
        if(NOT _f IN_LIST _vibe_engine_all)
            message(FATAL_ERROR "VIBE_ENGINE_COLD names ${_f}, which is not a source of vibe_engine")
        endif()
    endforeach()
    set(_vibe_engine_hot ${_vibe_engine_all})
    list(REMOVE_ITEM _vibe_engine_hot ${VIBE_ENGINE_COLD})
    # The cold files are an object library of their own (a precompiled header is only good for files
    # compiled with ITS optimisation switches: MSVC ignores a file's own - warning C4653), with everything
    # vibe_engine was given; their objects go into vibe_engine's library like the rest.
    add_library(vibe_engine_cold OBJECT ${VIBE_ENGINE_COLD})
    set_property(TARGET vibe_engine PROPERTY SOURCES ${_vibe_engine_hot} $<TARGET_OBJECTS:vibe_engine_cold>)
    foreach(_p INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_LIBRARIES)
        get_target_property(_v vibe_engine ${_p})
        if(_v)
            set_property(TARGET vibe_engine_cold PROPERTY ${_p} ${_v})
        endif()
    endforeach()
    target_compile_options(vibe_engine_cold PRIVATE ${VIBE_COLD_FLAGS})
    list(LENGTH VIBE_ENGINE_COLD _n_cold)
    list(LENGTH _vibe_engine_hot _n_hot)
    message(STATUS "Vibe dev build: ${_n_hot} engine files fully optimised, ${_n_cold} cold (${VIBE_COLD_FLAGS})")
endif()

# --- Precompiled headers (option VIBE_PCH; the rules are in src/engine/pch.h) ---
# The engine's .cpp files nearly all start with glm and the same standard headers; read once instead
# of ~170 times. (Not the Vulkan SDK: it brings <windows.h> and its macros - see pch.h.)
if(VIBE_PCH AND MSVC)
    target_precompile_headers(vibe_engine PRIVATE src/engine/pch.h)
    if(TARGET vibe_engine_cold)
        target_precompile_headers(vibe_engine_cold PRIVATE src/engine/pch.h)
    endif()
    # No precompiled header for a file compiled with other switches than the rest (fsr3: /EHa).
    set_source_files_properties(${VIBE_NO_PCH} PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    # The tests: the test framework and the maths, in every one of their files.
    target_precompile_headers(vibe_tests PRIVATE
        <catch2/catch_test_macros.hpp> <catch2/catch_approx.hpp>
        <glm/glm.hpp> <glm/geometric.hpp> <algorithm> <cmath> <cstdio> <string> <vector>)
    target_precompile_headers(vibe_anim_tests PRIVATE
        <catch2/catch_test_macros.hpp> <catch2/catch_approx.hpp>
        <glm/glm.hpp> <glm/geometric.hpp> <algorithm> <cmath> <cstdio> <string> <vector>)
endif()

# --- Profile-guided optimisation of the game's exe (ship builds; the recipe is tools/perf/pgo.sh) ---
#   instrument: the exe counts what it runs and writes build_ship/vibe!<n>.pgc when it exits
#   use:        the whole-program pass reads those counts (vibe.pgd) - hot code laid out together and
#               inlined harder, cold code small and out of the way
if(MSVC AND VIBE_SHIP)
    if(VIBE_PGO STREQUAL "instrument")
        target_link_options(vibe PRIVATE /GENPROFILE:PGD=${CMAKE_BINARY_DIR}/vibe.pgd)
    elseif(VIBE_PGO STREQUAL "use")
        target_link_options(vibe PRIVATE /USEPROFILE:PGD=${CMAKE_BINARY_DIR}/vibe.pgd)
    endif()
endif()

# --- A level's own code (src/engine/level_code.h; docs/systems/places.md "The level") ---
# What the city does - levels/city/code - is a library of its own, <build folder>/levels/city/city.dll, which the game loads before it
# makes its engine. It calls the engine's functions out of the exe: vibe_level_exports reads the library's object files, and the exe exports
# exactly the functions they ask for (level_code/city.def; what was found: level_code/city.txt). Three steps, in this order:
#   vibe_city_code (its objects)  ->  city.def  ->  vibe.exe + vibe.lib  ->  city.dll
add_executable(vibe_level_exports tools/dev/level_exports.cpp)
set(VIBE_LEVEL_DIR ${CMAKE_BINARY_DIR}/level_code)
file(MAKE_DIRECTORY ${VIBE_LEVEL_DIR})
# A number of the engine's headers: the game and a library made for other headers do not fit (looked at in every build, written when it changed)
add_custom_target(vibe_engine_stamp BYPRODUCTS ${VIBE_LEVEL_DIR}/engine_stamp.h
    COMMAND vibe_level_exports --stamp ${VIBE_LEVEL_DIR}/engine_stamp.h ${CMAKE_SOURCE_DIR}/src COMMENT "" VERBATIM)
add_dependencies(vibe_engine vibe_engine_stamp)
# (for the two files that read it alone: a folder of the build in every compile line would keep the folders from sharing what they compiled)
set_source_files_properties(src/engine/level_code.cpp PROPERTIES INCLUDE_DIRECTORIES ${VIBE_LEVEL_DIR})
set_source_files_properties(${CMAKE_SOURCE_DIR}/levels/city/code/city.cpp PROPERTIES INCLUDE_DIRECTORIES ${VIBE_LEVEL_DIR})
if(MSVC)
    file(GLOB VIBE_CITY_CODE CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/levels/city/code/*.cpp)
    add_library(vibe_city_code OBJECT ${VIBE_CITY_CODE})
    foreach(_p INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_LIBRARIES)      # (compiled as the engine's own files are)
        get_target_property(_v vibe_engine ${_p})
        if(_v)
            set_property(TARGET vibe_city_code PROPERTY ${_p} ${_v})
        endif()
    endforeach()
    target_include_directories(vibe_city_code PRIVATE levels/city/code)
    add_dependencies(vibe_city_code vibe_engine_stamp)
    if(VIBE_SHIP)
        target_compile_options(vibe_city_code PRIVATE $<$<CONFIG:Release>:/GL->)      # (its names must be readable before the link)
    endif()
    if(VIBE_PCH)
        target_precompile_headers(vibe_city_code PRIVATE src/engine/pch.h)
    endif()
    set(_libs vibe_engine vibe_core vibe_nav vibe_server_core vibe_live_engine vibe_anim vibe_mbricks vibe_anim_offline vibe_gltf
              vibe_ommlod imgui tinyexr glfw Jolt vk-bootstrap enet meshoptimizer)
    set(_files "")
    foreach(_l ${_libs})
        string(APPEND _files "$<TARGET_FILE:${_l}>\n")
    endforeach()
    file(GENERATE OUTPUT ${VIBE_LEVEL_DIR}/city.rsp CONTENT "--code\n$<JOIN:$<TARGET_OBJECTS:vibe_city_code>,\n>\n--engine\n${_files}")
    add_custom_command(OUTPUT ${VIBE_LEVEL_DIR}/city.def BYPRODUCTS ${VIBE_LEVEL_DIR}/city.txt
        COMMAND vibe_level_exports ${VIBE_LEVEL_DIR}/city.def ${VIBE_LEVEL_DIR}/city.txt @${VIBE_LEVEL_DIR}/city.rsp
        DEPENDS vibe_level_exports ${VIBE_LEVEL_DIR}/city.rsp $<TARGET_OBJECTS:vibe_city_code> ${_libs} COMMAND_EXPAND_LISTS VERBATIM
        COMMENT "What the city's code asks of the engine")
    target_sources(vibe PRIVATE ${VIBE_LEVEL_DIR}/city.def)
    set_target_properties(vibe PROPERTIES ENABLE_EXPORTS ON)
    add_library(vibe_city SHARED $<TARGET_OBJECTS:vibe_city_code>)
    set_target_properties(vibe_city PROPERTIES LINKER_LANGUAGE CXX OUTPUT_NAME city RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/levels/city
        ARCHIVE_OUTPUT_DIRECTORY ${VIBE_LEVEL_DIR} PDB_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/levels/city)
    target_link_libraries(vibe_city PRIVATE vibe Vulkan::Vulkan)
    if(NOT VIBE_SHIP AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
        target_link_options(vibe_city PRIVATE "$<$<CONFIG:Release>:/MAP>")      # (city.map: engine/code_hot.h, as vibe.map)
    endif()
endif()

# --- The compile cache every work folder shares ---
include(tools/cmake/vibe_cc.cmake)
if(APPLE)
    include(tools/cmake/macos_targets.cmake)
endif()
