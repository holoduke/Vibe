# The full terrain shader can exceed SPIR-V's temporary ID limit during
# shaderc's inlining. Compact the IDs after inlining, then run -O.
string(REPLACE " " ";" _opts "${ARGS}")
list(REMOVE_ITEM _opts -O)
function(terrain_step)
    execute_process(COMMAND ${ARGV} RESULT_VARIABLE rc ERROR_VARIABLE err)
    if(NOT "${rc}" STREQUAL "0")
        message(FATAL_ERROR "Terrain shader step failed (${rc}) ${err}")
    endif()
endfunction()
terrain_step("${GLSLC}" ${_opts} -O0 -MD -MF "${OUT}.d" -MT "${OUT}" "${SRC}" -o "${OUT}.raw")
terrain_step("${OPT}" --target-env=vulkan1.3 --max-id-bound=16777215 --eliminate-dead-functions --merge-return
    --inline-entry-points-exhaustive --eliminate-dead-functions --eliminate-local-single-block
    --eliminate-local-single-store --compact-ids "${OUT}.raw" -o "${OUT}.inline")
# The final optimization can leave millions of unused IDs. Keep driver
# lookup tables small (the higher bound is scratch space: the result is compacted, then validated) and remove debug records just as glslc -O does.
terrain_step("${OPT}" --target-env=vulkan1.3 --max-id-bound=16777215 -O --strip-debug --compact-ids "${OUT}.inline" -o "${OUT}.ready")
get_filename_component(_sdk "${OPT}" DIRECTORY)
find_program(_val spirv-val HINTS "${_sdk}" NO_CACHE REQUIRED)
terrain_step("${_val}" --target-env vulkan1.3 "${OUT}.ready")
file(RENAME "${OUT}.ready" "${OUT}")
file(REMOVE "${OUT}.inline" "${OUT}.raw")
