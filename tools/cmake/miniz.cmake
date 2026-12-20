# Asset packs, host checkpoints and the optional animation importer all
# use miniz directly. Keep the same ZIP and deflate implementation in each.
function(vibe_add_miniz)
    set(source GIT_REPOSITORY https://github.com/richgel999/miniz.git
               GIT_TAG 3.1.2 GIT_SHALLOW TRUE)
    if(COMMAND vibe_dep)
        vibe_dep(miniz ${source})
    else()
        FetchContent_Declare(miniz ${source})
    endif()
    # Scope upstream's generic options to this dependency.
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTS OFF)
    set(BUILD_EXAMPLES OFF)
    set(INSTALL_PROJECT OFF)
    FetchContent_MakeAvailable(miniz)
    # Upstream adds /Zi on MSVC. Our later /Z7 embeds symbols, but sccache
    # still expects a PDB. Bypass it for just these four small C files.
    if(MSVC AND CMAKE_C_COMPILER_LAUNCHER MATCHES "sccache")
        set_property(TARGET miniz PROPERTY C_COMPILER_LAUNCHER "")
    endif()
endfunction()

vibe_add_miniz()
