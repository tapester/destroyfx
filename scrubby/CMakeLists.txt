# Scrubby, every format this platform can build:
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
project(Scrubby LANGUAGES C CXX)
set(DFX_PLUGIN scrubby)
set(DFX_PLUGIN_TITLE "Scrubby")
set(DFX_PLUGIN_BUNDLE Scrubby)
set(DFX_PLUGIN_VERSION 1.1.1)
set(DFX_PLUGIN_SOURCES
    scrubbyformalities.cpp
    scrubbyprocess.cpp)
set(DFX_PLUGIN_GUI_SOURCES
    gui/scrubbyeditor.cpp)
set(DFX_PLUGIN_FONTS "${CMAKE_CURRENT_SOURCE_DIR}/../fonts/dfxsnooty10px.ttf")
set(DFX_SMOKE_DEFINITIONS SMOKE_SCRUBBY=1)
include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/dfx-plugin.cmake")
