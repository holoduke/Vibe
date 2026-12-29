# macOS only, read right after project(): what a macOS build needs before any target exists.
# Windows never reads this file; the engine's own files stay free of it (src/platform/macos/).
set(JPH_USE_DX12 OFF CACHE BOOL "" FORCE)      # (Jolt's compute backends: the game does not use them)
set(JPH_USE_VK OFF CACHE BOOL "" FORCE)
set(JPH_USE_MTL OFF CACHE BOOL "" FORCE)
set(GGML_METAL OFF CACHE BOOL "" FORCE)
set(_mac ${CMAKE_SOURCE_DIR}/src/platform/macos)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fms-extensions;-Wno-error=missing-field-initializers;SHELL:-include ${_mac}/compat.h>")
include_directories(BEFORE "$<$<COMPILE_LANGUAGE:CXX>:${_mac}/include>")
# The Windows libraries the targets name: empty here.
foreach(_lib ws2_32 winmm iphlpapi)
    add_library(${_lib} INTERFACE)
endforeach()
# No ray tracing in MoltenVK. The shaders are compiled with GLSL's ray query functions defined as "the ray meets
# nothing" (their files are the same ones Windows compiles, without these switches); the engine's side is
# src/platform/macos/vulkan_no_rt.cpp. No spaces or semicolons in a value: the recipes split the switches at them.
set(VIBE_PLATFORM_SHADER_DEFS -DVIBE_METAL=1
    "-DrayQueryEXT=int"
    "-DrayQueryInitializeEXT(q,s,f,m,o,a,d,b)=(q=0)"
    "-DrayQueryProceedEXT(q)=false"
    "-DrayQueryConfirmIntersectionEXT(q)=(q=0)"
    "-DrayQueryGetIntersectionTypeEXT(q,c)=0u"
    "-DrayQueryGetIntersectionTEXT(q,c)=0.0"
    "-DrayQueryGetIntersectionPrimitiveIndexEXT(q,c)=0"
    "-DrayQueryGetIntersectionGeometryIndexEXT(q,c)=0"
    "-DrayQueryGetIntersectionInstanceCustomIndexEXT(q,c)=0"
    "-DrayQueryGetIntersectionInstanceShaderBindingTableRecordOffsetEXT(q,c)=0u"
    "-DrayQueryGetIntersectionFrontFaceEXT(q,c)=false"
    "-DrayQueryGetIntersectionBarycentricsEXT(q,c)=vec2(0.0)"
    "-DrayQueryGetIntersectionObjectToWorldEXT(q,c)=mat4x3(1.0)"
    "-DrayQueryGetIntersectionWorldToObjectEXT(q,c)=mat4x3(1.0)"
    "-DrayQueryGetIntersectionObjectRayDirectionEXT(q,c)=vec3(0.0,0.0,1.0)"
    "-DrayQueryGetIntersectionObjectRayOriginEXT(q,c)=vec3(0.0)"
    "-DrayQueryGetIntersectionTriangleVertexPositionsEXT(q,c,v)=(q=0)")
