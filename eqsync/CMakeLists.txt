# EQ Sync, every format this platform can build:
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
project(EQSync LANGUAGES C CXX)
set(DFX_PLUGIN eqsync)
set(DFX_PLUGIN_TITLE "EQ Sync")
set(DFX_PLUGIN_BUNDLE EQSync)
set(DFX_PLUGIN_VERSION 1.1.1)
set(DFX_PLUGIN_SOURCES
    eqsync.cpp)
set(DFX_PLUGIN_GUI_SOURCES
    gui/eqsynceditor.cpp)
set(DFX_PLUGIN_FONTS )
set(DFX_SMOKE_DEFINITIONS SMOKE_GENERIC=1)
# the filter coefficients a0..b2 are parameters that the plugin recomputes while it processes, so flush() and
# process() end with different values; the same happens in Buffer Override (see there)
set(DFX_VALIDATOR_EXCLUDE param-set-events param-set-no-cookies param-set-wrong-namespace)
include("${CMAKE_CURRENT_SOURCE_DIR}/../cmake/dfx-plugin.cmake")
