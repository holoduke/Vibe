# DetourTileCache 1.6.0. Generate a private translation unit so shared dependency
# checkouts stay pristine. Recheck these workarounds when changing the pin.
function(vibe_fix_tile_cache)
    set(src "${recastnavigation_SOURCE_DIR}/DetourTileCache/Source/DetourTileCacheBuilder.cpp")
    set(dst "${CMAKE_CURRENT_BINARY_DIR}/DetourTileCacheBuilder.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${src}")
    file(READ "${src}" code)
    # A monotone region can meet other regions on its first and last rows.
    # Each row has at most 255 cells (the layer width is a byte).
    # Vertex removal also needs three shorts per edge and four bytes per vertex.
    foreach(pair IN ITEMS
        "DT_LAYER_MAX_NEIS = 16|DT_LAYER_MAX_NEIS = 2 * 255"
        "unsigned char nneis|unsigned short nneis"
        "unsigned char& an, unsigned char v|unsigned short& an, unsigned char v"
        "unsigned short edges[MAX_REM_EDGES]|unsigned short edges[MAX_REM_EDGES*3]"
        "unsigned char tverts[MAX_REM_EDGES*3]|unsigned char tverts[MAX_REM_EDGES*4]")
        string(REPLACE "|" ";" parts "${pair}")
        list(GET parts 0 old)
        list(GET parts 1 new)
        string(FIND "${code}" "${old}" pos)
        if(pos EQUAL -1)
            message(FATAL_ERROR "Review the Detour tile cache fix for ${old}")
        endif()
        string(REPLACE "${old}" "${new}" code "${code}")
    endforeach()
    file(CONFIGURE OUTPUT "${dst}" CONTENT "// Altered for Vibe. See tools/cmake/detour_tile_cache.cmake.\n${code}" @ONLY)
    get_target_property(sources DetourTileCache SOURCES)
    if(NOT src IN_LIST sources)
        message(FATAL_ERROR "DetourTileCache no longer builds ${src}")
    endif()
    list(REMOVE_ITEM sources "${src}")
    list(APPEND sources "${dst}")
    set_property(TARGET DetourTileCache PROPERTY SOURCES "${sources}")
endfunction()
vibe_fix_tile_cache()
