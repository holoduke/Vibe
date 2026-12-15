# One shader, through the shader cache (CMakeLists.txt "THE SHADER CACHE", docs/ARCHITECTURE.md "Build speed").
#   cmake -DGLSLC=<glslc> -DARGS="<switches>" -DSRC=<source> -DOUT=<out.spv> -DCACHE=<folder> -DGLSLC_ID=<id> -P shader_cache.cmake
# 1. glslc -E: the source with its includes and switches applied (a second at most), and the dependency
#    file for Ninja (<out>.d, naming <out>).
# 2. The key: that text + the switches + the compiler's version. In the cache: a copy. Not in it: the real
#    compile (from the source itself, so the bytes are what a plain build gives), then into the cache.
# A cache that cannot be written (no folder, a full disk) never fails the build: the shader is compiled.
string(REPLACE " " ";" _args "${ARGS}")
execute_process(
    COMMAND "${GLSLC}" ${_args} -E -MD -MF "${OUT}.d" -MT "${OUT}" "${SRC}" -o "${OUT}.pp"
    RESULT_VARIABLE _rc ERROR_VARIABLE _err)
if(NOT _rc EQUAL 0)
    file(REMOVE "${OUT}.pp")
    message(FATAL_ERROR "${_err}")
endif()
# The text names its files by their full path (`#line 1 "C:/.../shaders/x.glsl"`): taken out before the key is
# made, or every git worktree of the tree compiled every shader again - the terrain's builds are a minute each -
# and kept its own copies in the cache (it had grown to 24 GB by 2026-12-13). Nothing of the path is in the
# compiled shader (no -g).
file(READ "${OUT}.pp" _text)
file(REMOVE "${OUT}.pp")
get_filename_component(_src_dir "${SRC}" DIRECTORY)
string(REPLACE "${_src_dir}/" "" _text "${_text}")
string(SHA256 _text_hash "${_text}")
unset(_text)
if(OPT)
    file(SHA256 "${CMAKE_CURRENT_LIST_DIR}/terrain_opt.cmake" _recipe)
    file(TIMESTAMP "${OPT}" _opt_time UTC)
    string(APPEND GLSLC_ID "|${_recipe}|${_opt_time}")
endif()
string(SHA256 _key "${_text_hash}|${ARGS}|${GLSLC_ID}")
string(SUBSTRING "${_key}" 0 2 _sub)
set(_hit "${CACHE}/${_sub}/${_key}.spv")
if(EXISTS "${_hit}")
    file(COPY_FILE "${_hit}" "${OUT}" RESULT _copy_rc)
    if(_copy_rc EQUAL 0)
        file(TOUCH "${OUT}")              # (Ninja: made now)
        file(TOUCH_NOCREATE "${_hit}")    # (the cache's clean-up keeps what was used lately)
        return()
    endif()
endif()
if(OPT)
    include("${CMAKE_CURRENT_LIST_DIR}/terrain_opt.cmake")
else()
    execute_process(
        COMMAND "${GLSLC}" ${_args} "${SRC}" -o "${OUT}"
        RESULT_VARIABLE _rc ERROR_VARIABLE _err)
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "${_err}")
    endif()
    if(_err)
        message(STATUS "${_err}")
    endif()
endif()
# Into the cache under a temporary name first: two build folders may compile the same shader at once.
string(RANDOM LENGTH 8 _rnd)
file(MAKE_DIRECTORY "${CACHE}/${_sub}")
file(COPY_FILE "${OUT}" "${_hit}.${_rnd}.tmp" RESULT _copy_rc)
if(_copy_rc EQUAL 0)
    file(RENAME "${_hit}.${_rnd}.tmp" "${_hit}" RESULT _mv_rc)
    if(NOT _mv_rc EQUAL 0)
        file(REMOVE "${_hit}.${_rnd}.tmp")
    endif()
endif()
