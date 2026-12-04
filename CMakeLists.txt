# All plugins in one build (open this folder in VS Code). Each plugin also still builds on its own
# from its folder, with its own presets.
#   cmake --preset macos-release && cmake --build --preset macos-release    # everything, one after another
#   cmake --build --preset macos-release --target scrubby                   # one plugin, all its formats
#   cmake --build --preset macos-release --target scrubby-clap              # one plugin, one format
# Plugin targets: the names in DFX_PLUGINS below (to add a plugin: its CMakeLists.txt + its name in that list).
# Presets and requirements are the ones in the plugin folders, see their CMakeLists.txt.
cmake_minimum_required(VERSION 3.24)
if(CMAKE_HOST_APPLE)
    set(CMAKE_OSX_ARCHITECTURES arm64)
    set(CMAKE_OSX_DEPLOYMENT_TARGET 13.3)
endif()
project(DestroyFX LANGUAGES C CXX)
enable_testing()
set(DFX_PLUGINS bufferoverride scrubby transverb skidder rezsynth eqsync geometer midigater monomaker polarizer)
foreach(plugin ${DFX_PLUGINS})
    add_subdirectory(${plugin})
endforeach()
add_custom_target(all-plugins DEPENDS ${DFX_PLUGINS})
