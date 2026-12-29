#!/bin/bash
# Builds the game on macOS (Apple silicon) into build_mac/. Needs: Xcode's command line tools, and
#   brew install cmake vulkan-loader vulkan-headers molten-vk shaderc spirv-tools
# RelWithDebInfo: CMakeLists.txt adds link-time optimisation to Release here, minutes at every link.
set -e
cd "$(dirname "$0")/../.."
[ -f build_mac/CMakeCache.txt ] || cmake -S . -B build_mac -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    "-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=-O2 -DNDEBUG" "-DCMAKE_C_FLAGS_RELWITHDEBINFO=-O2 -DNDEBUG"
nice cmake --build build_mac --target vibe -j "$(($(sysctl -n hw.ncpu) - 2))"
