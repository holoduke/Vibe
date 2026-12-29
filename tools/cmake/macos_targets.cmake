# macOS only, read at the end of CMakeLists.txt: the files written against windows.h give way to src/platform/macos/.
set_source_files_properties(src/engine/video_rec.cpp src/engine/video_play.cpp src/gpu_yield.cpp PROPERTIES HEADER_FILE_ONLY ON)
target_sources(vibe_engine PRIVATE src/platform/macos/video_rec_off.cpp src/platform/macos/video_play_off.cpp src/platform/macos/platform.cpp
    src/platform/macos/vulkan_no_rt.cpp)
target_include_directories(vibe_engine PRIVATE src)
target_link_libraries(vibe_engine PUBLIC "-framework QuartzCore")
set_source_files_properties(src/engine/vk_engine/core/setup.cpp PROPERTIES COMPILE_DEFINITIONS VIBE_NO_RT)      # (what the device must have)
# GLFW tells the pixels of the Retina screen also when the window has one pixel to a point; the engine then made its swapchain
# and every render target again at each frame, and ImGui drew twice too large (platform.cpp: the size as it is).
set_source_files_properties(src/engine/window.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp PROPERTIES
    COMPILE_DEFINITIONS glfwGetFramebufferSize=vibe_mac_framebuffer_size)
# The city's own code (levels/city/code, city.dll on Windows): the same files, linked into the game.
file(GLOB _city CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/levels/city/code/*.cpp)
add_library(vibe_city_code OBJECT ${_city})
foreach(_p INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_LIBRARIES)
    get_target_property(_v vibe_engine ${_p})
    if(_v)
        set_property(TARGET vibe_city_code PROPERTY ${_p} ${_v})
    endif()
endforeach()
target_link_libraries(vibe_city_code PRIVATE vibe_engine)
target_sources(vibe PRIVATE src/platform/macos/city_entry.cpp $<TARGET_OBJECTS:vibe_city_code>)
