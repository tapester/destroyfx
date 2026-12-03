# Transverb, every format this platform can build:
#   macOS (Apple Silicon): AUv2 and CLAP
#   Windows (MSYS2 CLANG64; GCC lacks the 16-byte atomics the library needs): CLAP, plus
#     VST2 if you put the VST 2 SDK into vstsdk/ (see its README). Downloads its own older VSTGUI
#   Linux: CLAP without GUI; needs Clang 20 with libc++
# macOS needs the submodules: git submodule update --init --depth 1 vstgui AudioUnitSDK
# From this directory (presets: linux-, macos- or windows- with debug or release):
#   cmake --preset macos-release && cmake --build --preset macos-release && ctest --preset macos-release
# ctest also runs clap-validator if installed.
cmake_minimum_required(VERSION 3.24)
if(CMAKE_HOST_APPLE)
    set(CMAKE_OSX_ARCHITECTURES arm64)
    set(CMAKE_OSX_DEPLOYMENT_TARGET 13.3)
endif()
project(Transverb LANGUAGES C CXX)
set(DFX_PLUGIN transverb)
set(DFX_PLUGIN_TITLE "Transverb")
set(DFX_PLUGIN_BUNDLE Transverb)
set(DFX_PLUGIN_VERSION 1.5.3)
set(DFX_PLUGIN_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/../dfx-library/firfilter.cpp"
    transverbformalities.cpp
    transverbprocess.cpp)
set(DFX_PLUGIN_GUI_SOURCES
    gui/transverbeditor.cpp)
set(DFX_PLUGIN_FONTS "${CMAKE_CURRENT_SOURCE_DIR}/../fonts/dfxsnooty10px.ttf")
set(DFX_PLUGIN_DEFINITIONS DFX_IIRFILTER_USE_OPTIMIZATION_FOR_EXCLUSIVELY_LP_HP_NOTCH)
set(DFX_SMOKE_DEFINITIONS SMOKE_TRANSVERB=1)
include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/dfx-plugin.cmake")
