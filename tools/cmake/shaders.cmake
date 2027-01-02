# The scene's depth buffer with near = 1 and far = 0. One switch for the C++ (VIBE_REVZ: the projection,
# the depth tests, the clears, what the upscalers are told) and for every shader (-DVIBE_REVZ=1).
# ON since 2026-11-30 (checked by picture against the standard build: forest, station, roadside day and night,
# river, snow, glass, the aircraft; DLSS RR, FSR 2 and 3, no upscaler). -DVIBE_STANDARD_DEPTH=ON builds the old
# way round (a new option name: an existing build folder's cache then takes the new default).
option(VIBE_STANDARD_DEPTH "The scene's depth buffer the old way round: 0 (near) to 1 (far)" OFF)
set(VIBE_REVZ_DEF)
if(NOT VIBE_STANDARD_DEPTH)
    add_compile_definitions(VIBE_REVZ=1)
    set(VIBE_REVZ_DEF -DVIBE_REVZ=1)
endif()

# --- Shader compilation ---
file(GLOB SHADER_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/shaders/*.vert"
    "${CMAKE_SOURCE_DIR}/shaders/*.frag"
    "${CMAKE_SOURCE_DIR}/shaders/*.tesc"
    "${CMAKE_SOURCE_DIR}/shaders/*.tese"
    "${CMAKE_SOURCE_DIR}/shaders/*.comp")

set(SHADER_OUTPUT_DIR "${CMAKE_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY ${SHADER_OUTPUT_DIR})

# How every shader is compiled (glslc = glslang + spirv-opt, from the Vulkan SDK):
#   --target-env=vulkan1.3  SPIR-V 1.6. The game asks for Vulkan 1.4 and runs on 1.3 too (setup.cpp), so the
#                           shaders stay valid for 1.3; `vulkan1.4` gives the same bytes (checked 2026-12-03).
#   -O                      spirv-opt's performance passes (inlining, dead code, scalar replacement, CSE ...).
#                           Not optional: without it the driver needs far more memory and time for the terrain.
#   -MD -MF <out>.d         the files a shader really includes, for Ninja: editing one .glsl rebuilds its
#                           users only (until 2026-12-03 every shader depended on every .glsl).
set(VIBE_GLSLC_FLAGS --target-env=vulkan1.3 -O ${VIBE_REVZ_DEF} ${VIBE_PLATFORM_SHADER_DEFS})      # (the last: empty but on macOS, macos.cmake)

# THE SHADER CACHE (tools/cmake/shader_cache.cmake; option VIBE_SHADER_CACHE, on): the nine builds of the
# terrain shader are 30 - 60 s of spirv-opt each, and every build folder (build/, build_ship/, build_<name>/)
# made them again from the same text. A shader is now preprocessed first (glslc -E, a second at most); the
# text + the switches + the compiler's version are the key of the finished .spv in a folder OUTSIDE the
# tree (VIBE_CACHE_DIR, default %LOCALAPPDATA%/vibe_build_cache). A text seen before is a file copy.
option(VIBE_SHADER_CACHE "Keep compiled shaders in a cache outside the tree, shared by all build folders" ON)
if(NOT VIBE_CACHE_DIR)
    if(DEFINED ENV{VIBE_CACHE_DIR})
        file(TO_CMAKE_PATH "$ENV{VIBE_CACHE_DIR}" VIBE_CACHE_DIR)
    elseif(DEFINED ENV{LOCALAPPDATA})
        file(TO_CMAKE_PATH "$ENV{LOCALAPPDATA}/vibe_build_cache" VIBE_CACHE_DIR)
    else()
        set(VIBE_CACHE_DIR "${CMAKE_SOURCE_DIR}/../vibe_build_cache")
    endif()
endif()
set(VIBE_CACHE_DIR "${VIBE_CACHE_DIR}" CACHE PATH "Build caches outside the tree (compiled shaders; sccache has its own setting)")
execute_process(COMMAND ${Vulkan_GLSLC_EXECUTABLE} --version OUTPUT_VARIABLE _vibe_glslc_ver ERROR_QUIET)
string(SHA256 VIBE_GLSLC_ID "${_vibe_glslc_ver}")
string(SUBSTRING "${VIBE_GLSLC_ID}" 0 12 VIBE_GLSLC_ID)
# The cache's clean-up: a compiled shader nobody has used for VIBE_SHADER_CACHE_DAYS days is deleted (a hit
# touches its file). Looked at when CMake configures, at most once a day on a machine (the store had grown to
# 24 GB / 40 000 files by 2026-12-13: nothing ever left it).
set(VIBE_SHADER_CACHE_DAYS 4 CACHE STRING "Compiled shaders unused for this many days leave the shader cache")
if(VIBE_SHADER_CACHE AND EXISTS "${VIBE_CACHE_DIR}/shaders")
    string(TIMESTAMP _vibe_today "%Y-%m-%d")
    set(_vibe_swept "")
    if(EXISTS "${VIBE_CACHE_DIR}/shaders/.swept")
        file(READ "${VIBE_CACHE_DIR}/shaders/.swept" _vibe_swept)
    endif()
    if(NOT _vibe_swept STREQUAL _vibe_today)
        file(WRITE "${VIBE_CACHE_DIR}/shaders/.swept" "${_vibe_today}")
        string(TIMESTAMP _vibe_now "%s")
        math(EXPR _vibe_old "${_vibe_now} - ${VIBE_SHADER_CACHE_DAYS} * 86400")
        file(GLOB_RECURSE _vibe_cached "${VIBE_CACHE_DIR}/shaders/*.spv" "${VIBE_CACHE_DIR}/shaders/*.tmp")
        set(_vibe_gone 0)
        foreach(_f ${_vibe_cached})
            file(TIMESTAMP "${_f}" _t "%s")
            if(_t AND _t LESS _vibe_old)
                file(REMOVE "${_f}")
                math(EXPR _vibe_gone "${_vibe_gone} + 1")
            endif()
        endforeach()
        list(LENGTH _vibe_cached _vibe_n)
        message(STATUS "Vibe shader cache: ${_vibe_n} compiled shaders, ${_vibe_gone} unused for ${VIBE_SHADER_CACHE_DAYS} days deleted")
    endif()
endif()

# vibe_shader(<output name> <source in shaders/> [STAGE <stage>] [DEFS -DA=1 ...] [NOTE <words>])
# One compiled shader: build/shaders/<output name>.spv from shaders/<source>. A second BUILD of a source
# (other DEFS, e.g. cube_gbuf.frag from cube.frag) needs STAGE, as its name no longer says what it is.
# Every shader made here is also written to <shaders>/hot_manifest.txt with its plain glslc command:
# the running game compiles a changed shader with exactly that (engine/shader_hot.h, VIBE_HOT=1).
set(COMPILED_SHADERS)
set(VIBE_HOT_MANIFEST "")
get_filename_component(_vibe_sdk_bin "${Vulkan_GLSLC_EXECUTABLE}" DIRECTORY)
find_program(VIBE_SPIRV_OPT spirv-opt HINTS "${_vibe_sdk_bin}" REQUIRED)
function(vibe_shader OUT_NAME SRC_NAME)
    cmake_parse_arguments(S "" "STAGE;NOTE" "DEFS" ${ARGN})
    set(_src "${CMAKE_SOURCE_DIR}/shaders/${SRC_NAME}")
    set(_out "${SHADER_OUTPUT_DIR}/${OUT_NAME}.spv")
    set(_args ${VIBE_GLSLC_FLAGS} ${S_DEFS})
    if(S_STAGE)
        list(APPEND _args -fshader-stage=${S_STAGE})
    endif()
    set(_note "Compiling shader ${OUT_NAME}")
    if(S_NOTE)
        set(_note "Compiling shader ${OUT_NAME} (${S_NOTE})")
    endif()
    set(_compiler "")
    set(_own_cache FALSE)
    set(_opt "")
    set(_extra_dep "")
    string(REPLACE ";" " " _args_text "${_args}")
    if(SRC_NAME STREQUAL "terrain_raymarch.frag" AND
       ("-DVIBE_GROUND=1" IN_LIST _args OR "-DVIBE_LITE=1" IN_LIST _args OR "-DVIBE_WATER=1" IN_LIST _args))
        set(_opt "${VIBE_SPIRV_OPT}")
        set(_extra_dep "${CMAKE_SOURCE_DIR}/tools/cmake/terrain_opt.cmake")
        set(_compiler "${CMAKE_COMMAND}" "-DGLSLC=${Vulkan_GLSLC_EXECUTABLE}" "-DOPT=${_opt}"
            "-DARGS=${_args_text}" "-DSRC=${_src}" "-DOUT=${_out}" -P "${_extra_dep}")
    elseif(SRC_NAME STREQUAL "terrain_raymarch.frag")
        # Other terrain variants still need a compact, validated ID space.
        # This recipe caches the unoptimized input itself.
        find_program(VIBE_VAL spirv-val HINTS "${_vibe_sdk_bin}" REQUIRED)
        set(_extra_dep "${CMAKE_SOURCE_DIR}/tools/cmake/terrain_shader.cmake")
        set(_cache "")
        if(VIBE_SHADER_CACHE)
            set(_cache "${VIBE_CACHE_DIR}/shaders")
        endif()
        set(_compiler "${CMAKE_COMMAND}" "-DGLSLC=${Vulkan_GLSLC_EXECUTABLE}" "-DOPT=${VIBE_SPIRV_OPT}"
            "-DVAL=${VIBE_VAL}" "-DARGS=${_args_text}" "-DSRC=${_src}" "-DOUT=${_out}"
            "-DCACHE_DIR=${_cache}" -P "${_extra_dep}")
        set(_own_cache TRUE)
    else()
        set(_compiler "${Vulkan_GLSLC_EXECUTABLE}" ${_args} -MD -MF "${_out}.d" "${_src}" -o "${_out}")
    endif()
    set(_build ${_compiler})
    if(VIBE_SHADER_CACHE AND NOT _own_cache)
        set(_build "${CMAKE_COMMAND}" "-DGLSLC=${Vulkan_GLSLC_EXECUTABLE}" "-DOPT=${_opt}"
            "-DARGS=${_args_text}" "-DSRC=${_src}" "-DOUT=${_out}"
            "-DCACHE=${VIBE_CACHE_DIR}/shaders" "-DGLSLC_ID=${VIBE_GLSLC_ID}"
            -P "${CMAKE_SOURCE_DIR}/tools/cmake/shader_cache.cmake")
        list(APPEND _extra_dep "${CMAKE_SOURCE_DIR}/tools/cmake/shader_cache.cmake")
    endif()
    add_custom_command(OUTPUT ${_out} COMMAND ${_build}
        DEPENDS ${_src} ${_extra_dep} COMMENT "${_note}" DEPFILE ${_out}.d VERBATIM)
    list(APPEND COMPILED_SHADERS ${_out})
    set(COMPILED_SHADERS "${COMPILED_SHADERS}" PARENT_SCOPE)
    list(JOIN _compiler "\" \"" _cmd)
    set(_plain "\"${_cmd}\"")
    set(VIBE_HOT_MANIFEST "${VIBE_HOT_MANIFEST}${OUT_NAME}\t${_src}\t${_plain}\n" PARENT_SCOPE)
endfunction()

# Every shader file as it is ...
# (terrain_raymarch.frag.spv is the terrain's ground pass: no water shading - terrain_water_pass.frag below.
#  Ground, lite and water use terrain_opt.cmake to compact temporary IDs during optimization.)
foreach(SHADER ${SHADER_SOURCES})
    get_filename_component(SHADER_NAME ${SHADER} NAME)
    if(SHADER_NAME STREQUAL "terrain_raymarch.frag")
        vibe_shader(${SHADER_NAME} ${SHADER_NAME} DEFS -DVIBE_GROUND=1)
    else()
        vibe_shader(${SHADER_NAME} ${SHADER_NAME})
    endif()
endforeach()

# ... and the other builds of some of them (the same source, other switches):
# Scaled internal TAA uses a different filter at the first display-sized pass.
foreach(PASS post_copy mblur dof_comb)
    vibe_shader(${PASS}_resolve.comp ${PASS}.comp STAGE comp DEFS -DVIBE_SPATIAL_RESOLVE=1 NOTE "spatial resolve")
endforeach()

vibe_shader(veg_groups_hiz.comp veg_groups.comp STAGE comp DEFS -DVIBE_GROUP_HIZ=1 NOTE "Vegetation group terrain occlusion")
vibe_shader(tuft_place_turf.comp tuft_place.comp STAGE comp DEFS -DVIBE_PLACE_ONLY=1 NOTE "the short grass alone")
vibe_shader(tuft_place_stones.comp tuft_place.comp STAGE comp DEFS -DVIBE_PLACE_ONLY=9 NOTE "the stone carpet alone")
vibe_shader(tuft_place_tiles.comp tuft_place.comp STAGE comp DEFS -DVIBE_PLACE_ONLY=0 -DVIBE_PLACE_TILES=1 NOTE "which tiles of the land can be seen")
vibe_shader(veg_vote.comp veg_cull.comp STAGE comp DEFS -DVIBE_VEG_VOTE=1 NOTE "Subgroup vegetation compaction")
vibe_shader(terrain_patch.mesh terrain_patch.vert STAGE mesh DEFS -DVIBE_PATCH_MESH=1 NOTE "Patch meshlets")
# The small plants' two other builds (scatter.frag "THREE BUILDS"): the loose stones, and the grass with the heath.
vibe_shader(scatter_stones.vert scatter.vert STAGE vert DEFS -DVIBE_STONES=1 NOTE "loose stones")
vibe_shader(scatter_stones.frag scatter.frag STAGE frag DEFS -DVIBE_STONES=1 NOTE "loose stones")
vibe_shader(scatter_blades.vert scatter.vert STAGE vert DEFS -DVIBE_BLADES=1 NOTE "grass and heath")
vibe_shader(scatter_blades.frag scatter.frag STAGE frag DEFS -DVIBE_BLADES=1 NOTE "grass and heath")
vibe_shader(veg_card_gbuf.frag cube.frag STAGE frag DEFS -DVIBE_GBUFFER_ONLY=1 -DVIBE_VEG_CARD=1 NOTE "Baked tree impostors")
vibe_shader(veg_flat_depth.frag veg_imp_depth.frag STAGE frag DEFS -DVIBE_VEG_FLAT_CARD=1 NOTE "Baked tree coverage at raster depth")
vibe_shader(veg_flat_gbuf.frag cube.frag STAGE frag DEFS -DVIBE_GBUFFER_ONLY=1 -DVIBE_VEG_CARD=1 -DVIBE_VEG_FLAT_CARD=1 NOTE "Early depth for distant trees")
vibe_shader(veg_gbuf.frag cube.frag STAGE frag DEFS -DVIBE_GBUFFER_ONLY=1 -DVIBE_VEG_ONLY=1 NOTE "plants of any kind")
vibe_shader(veg_mesh_gbuf.frag cube.frag STAGE frag DEFS -DVIBE_GBUFFER_ONLY=1 -DVIBE_VEG_MESH=1 NOTE "Early depth for vegetation meshes")
vibe_shader(veg_mesh_depth.frag veg_depth.frag STAGE frag DEFS -DVIBE_VEG_MESH=1 NOTE "Matching vegetation raster depth")
# G-buffer-only cube.frag: all forward lighting (RT shadows, path-traced GI, AO, fog) compiled out. For
# brushes / props / mesh terrain whenever the deferred lighting pass owns their shading.
# VIBE_OBJECT_ONLY: no plant, no person, no mesh terrain - they have programs of their own, and a pixel of a wall paid for
# them in registers (docs/systems/build-and-release.md "Shader size"). The skinned bodies' own: cube_gbuf_skin.
vibe_shader(cube_gbuf.frag cube.frag STAGE frag DEFS -DVIBE_GBUFFER_ONLY=1 -DVIBE_OBJECT_ONLY=1 NOTE "G-buffer-only variant")
vibe_shader(cube_gbuf_skin.frag cube.frag STAGE frag DEFS -DVIBE_GBUFFER_ONLY=1 -DVIBE_SKIN_ONLY=1 NOTE "people and sharks")
vibe_shader(cube_skin_far.vert cube_skin.vert STAGE vert DEFS -DVIBE_SKIN_FAR=1 NOTE "people small on the screen, with people_far.frag")
vibe_shader(people_far.frag people.frag STAGE frag DEFS -DPEOPLE_FAR=1 NOTE "people small on the screen")
# ... with is_terrain a compile-time constant: the brush / prop / castle-mesh paths are compiled out of the
# mesh-terrain pipeline (lower register pressure on the biggest raster pass).
vibe_shader(cube_gbuf_terrain.frag cube.frag STAGE frag DEFS -DVIBE_GBUFFER_ONLY=1 -DVIBE_TERRAIN_ONLY=1 NOTE "terrain-only G-buffer variant")
# The batched mesh-part draws (vk_engine/render/mesh_part_cull.cpp, shaders/part_batch.glsl): cube.vert and
# cube.frag reading each part's constants from a record by gl_InstanceIndex instead of push constants.
vibe_shader(cube_batch.vert cube.vert STAGE vert DEFS -DVIBE_PART_BATCH=1 NOTE "batched mesh parts")
vibe_shader(cube_batch.frag cube.frag STAGE frag DEFS -DVIBE_PART_BATCH=1 NOTE "batched mesh parts")
vibe_shader(cube_gbuf_batch.frag cube.frag STAGE frag DEFS -DVIBE_PART_BATCH=1 -DVIBE_GBUFFER_ONLY=1 -DVIBE_OBJECT_ONLY=1 -DVIBE_ROCK_ELSEWHERE=1 NOTE "batched mesh parts")
# ... and the rock among them (formations, cliff walls, a place's bedrock) by itself: 80 registers a pixel for 128, a quarter of the size.
vibe_shader(cube_gbuf_rock_batch.frag cube.frag STAGE frag DEFS -DVIBE_PART_BATCH=1 -DVIBE_GBUFFER_ONLY=1 -DVIBE_OBJECT_ONLY=1 -DVIBE_ROCK_ONLY=1 NOTE "batched rock")
vibe_shader(cube_depth_batch.frag cube_depth.frag STAGE frag DEFS -DVIBE_PART_BATCH=1 NOTE "batched mesh parts")
# Deferred lighting that reads a hit triangle's corners (VK_KHR_ray_tracing_position_fetch): the true
# normal at a bounce / reflection hit (light_port.cpp). Bound when the GPU has it.
vibe_shader(deferred_lighting_pf.frag deferred_lighting.frag STAGE frag DEFS -DVIBE_LP_POSFETCH=1 NOTE "position-fetch variant")
vibe_shader(refl_trace_pf.comp refl_trace.comp STAGE comp DEFS -DVIBE_LP_POSFETCH=1 NOTE "reflections' rays with position fetch")
vibe_shader(refl_sort_pf.rgen refl_trace.comp STAGE rgen DEFS -DRF_SORT=1 -DVIBE_LP_POSFETCH=1 NOTE "reflections' rays, sorted by the card")
vibe_shader(deferred_lighting_amd.frag deferred_lighting.frag STAGE frag DEFS -DVIBE_TRACE_MESH_SNOW=1 NOTE "AMD shelter trace")
vibe_shader(deferred_lighting_amd_pf.frag deferred_lighting.frag STAGE frag DEFS -DVIBE_TRACE_MESH_SNOW=1 -DVIBE_LP_POSFETCH=1 NOTE "AMD shelter trace with position fetch")
# The sky and the pre-lit pixels of the lighting pass, drawn first; they mark a depth mask the lighting pipeline is
# tested against (deferred_lighting.cpp, "rplay" 2026-12-20). One variant for every GPU: none of the defines above
# reaches the pass-through branch.
vibe_shader(deferred_lighting_pass.frag deferred_lighting.frag STAGE frag DEFS -DDL_PASSTHRU=1 NOTE "sky and pre-lit pixels")
# Selective FP16 arithmetic, preserving geometry, depth and HDR accumulation.
vibe_shader(clouds_half.comp clouds.comp STAGE comp DEFS -DVIBE_FP16_EFFECTS=1 NOTE "FP16 cloud weights")
vibe_shader(deferred_lighting_half.frag deferred_lighting.frag STAGE frag DEFS -DVIBE_FP16_EFFECTS=1 NOTE "FP16 lighting")
vibe_shader(deferred_lighting_pf_half.frag deferred_lighting.frag STAGE frag DEFS -DVIBE_FP16_EFFECTS=1 -DVIBE_LP_POSFETCH=1 NOTE "FP16 lighting position fetch")
vibe_shader(deferred_lighting_amd_half.frag deferred_lighting.frag STAGE frag DEFS -DVIBE_FP16_EFFECTS=1 -DVIBE_TRACE_MESH_SNOW=1 NOTE "FP16 AMD lighting")
vibe_shader(deferred_lighting_amd_pf_half.frag deferred_lighting.frag STAGE frag DEFS -DVIBE_FP16_EFFECTS=1 -DVIBE_TRACE_MESH_SNOW=1 -DVIBE_LP_POSFETCH=1 NOTE "FP16 AMD lighting position fetch")
# compose.frag for a frame with the eye in clear air near the ground (COMPOSE_PLAIN, frame.cpp).
vibe_shader(compose_plain.frag compose.frag STAGE frag DEFS -DCOMPOSE_PLAIN=1 NOTE "compose without lens, water, rainbow and planet")
# compose.frag's sun shafts, added to the render-resolution scene colour BEFORE the upscaler, so their
# edges are resolved over time with everything else.
vibe_shader(sun_shafts.frag compose.frag STAGE frag DEFS -DSUN_SHAFTS=1 NOTE "compose sun-shaft variant")
# Clouds in front of the land (camera inside or above the cloud layer), also before the upscaler.
vibe_shader(clouds_over.frag compose.frag STAGE frag DEFS -DCLOUDS_OVER=1 NOTE "compose clouds-over-land variant")
# The sights' lenses drawn after the upscaler, at the output's resolution (glass.cpp glass_draw_lenses_hr).
vibe_shader(glass_lens_hr.frag glass.frag STAGE frag DEFS -DLENS_HR=1 NOTE "lenses after the upscaler")
# compose.frag's sky written into the render-res scene colour BEFORE DLSS, so DLSS upscales a finished sky.
vibe_shader(sky_fill.frag compose.frag STAGE frag DEFS -DSKY_FILL=1 NOTE "compose sky-fill variant")
# The ray-marched terrain's builds (one source, shaders/terrain_raymarch.frag):
#   summer   no winter code (snow layer, footprints, ice): bound whenever there is no snow
#   lite     the "first start" build: small, compiled by the driver in a moment; the game runs on it while
#            the full shader compiles in the background (VIBE_LITE in the shader)
#   bake     the baked ground texture (VIBE_BAKE; shaders/terrain_rm_bake.glsl): the material code alone
#   sun cache  the ground's cached sun visibility (vk_engine/render/ground_sun.cpp): one shadow ray a texel
#   march lo the low-resolution march: "how far can a ray go before the ground comes near"
#   water    the mesh terrain's water; water pass / hit: the passes of vk_engine/water/terrain_water_pass.cpp
vibe_shader(terrain_reduced.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_GROUND=1 -DVIBE_REDUCED=1 NOTE "reduced shading without grid reads")
vibe_shader(terrain_raymarch_summer.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_SUMMER=1 -DVIBE_GROUND=1 NOTE "no winter code")
vibe_shader(terrain_ground_read.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_SUMMER=1 -DVIBE_GROUND=1 -DVIBE_GROUND_READ=1 NOTE "the ground read from its baked picture")
vibe_shader(terrain_water_lite.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_LITE=1 -DVIBE_LITE_MASK=65023 -DVIBE_LITE_WATER=1 NOTE "flat water until the water pass is compiled")
vibe_shader(terrain_raymarch_lite.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_LITE=1 -DVIBE_LITE_MASK=65023 NOTE "first-start variant")
vibe_shader(terrain_bake.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_BAKE=1 NOTE "baked ground texture variant")
vibe_shader(ground_sun_cache.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_BAKE=1 -DVIBE_SUN_CACHE=1 NOTE "the ground's cached sun visibility")
vibe_shader(terrain_march_distance.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_MARCH_ONLY=1 -DVIBE_MARCH_DISTANCE_ONLY=1 NOTE "distance and grass seed only")
vibe_shader(terrain_march_lo.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_MARCH_ONLY=1 NOTE "refined terrain hit and block shadows")
vibe_shader(water.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_WATER=1 NOTE "terrain_raymarch water variant")
vibe_shader(terrain_water_pass.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_WATER_PASS=1 NOTE "the terrain's water pass")
vibe_shader(terrain_hit.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_HIT=1 NOTE "the terrain's hit pass")
vibe_shader(terrain_hit_patches.frag terrain_raymarch.frag STAGE frag DEFS -DVIBE_HIT=1 -DVIBE_PATCHES_ONLY=1 NOTE "the hit pass while the patches draw the ground")

file(GENERATE OUTPUT "${SHADER_OUTPUT_DIR}/hot_manifest.txt" CONTENT "${VIBE_HOT_MANIFEST}")

if(COMPILED_SHADERS)
    add_custom_target(shaders ALL DEPENDS ${COMPILED_SHADERS})
    if(TARGET vibe)
        add_dependencies(vibe shaders)
    endif()
endif()
