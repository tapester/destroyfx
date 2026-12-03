# Buffer Override, every format this platform can build:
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
project(BufferOverride LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(DFX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(DFX_LIBRARY "${DFX_ROOT}/dfx-library")
set(DFX_GUI "${DFX_ROOT}/dfxgui")
set(VSTGUI "${DFX_ROOT}/vstgui/vstgui")

# sources that every format uses
set(DSP_SOURCES
    "${DFX_LIBRARY}/dfxplugin.cpp"
    "${DFX_LIBRARY}/dfxparameter.cpp"
    "${DFX_LIBRARY}/dfxsettings.cpp"
    "${DFX_LIBRARY}/dfxmidi.cpp"
    "${DFX_LIBRARY}/dfxenvelope.cpp"
    "${DFX_LIBRARY}/temporatetable.cpp"
    "${DFX_LIBRARY}/iirfilter.cpp"
    "${DFX_LIBRARY}/lfo.cpp"
    bufferoverrideformalities.cpp
    bufferoverridemidi.cpp
    bufferoverrideprocess.cpp)
set(GUI_SOURCES
    "${DFX_GUI}/dfxguieditor.cpp"
    "${DFX_GUI}/dfxguibutton.cpp"
    "${DFX_GUI}/dfxguitextdisplay.cpp"
    "${DFX_GUI}/dfxguislider.cpp"
    "${DFX_GUI}/dfxguidialog.cpp"
    "${DFX_GUI}/dfxguicontrol.cpp"
    gui/bufferoverrideeditor.cpp
    gui/bufferoverrideview.cpp)

# the settings that every format's target shares
function(bufferoverride_common target)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${DFX_LIBRARY}")
    if(MSVC)
        target_compile_options(${target} PRIVATE "/FI${CMAKE_CURRENT_SOURCE_DIR}/bufferoverridedef.h")
    else()
        target_compile_options(${target} PRIVATE "SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/bufferoverridedef.h\"")
    endif()
endfunction()

function(bufferoverride_gui target)
    target_sources(${target} PRIVATE ${GUI_SOURCES})
    target_include_directories(${target} PRIVATE "${DFX_GUI}" "${VSTGUI}" "${VSTGUI}/plugin-bindings")
    target_compile_definitions(${target} PRIVATE VSTGUI_ENABLE_DEPRECATED_METHODS=0)
endfunction()

if(APPLE)
    set(CMAKE_OBJCXX_STANDARD 23)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    enable_language(OBJC OBJCXX)
    set(AU_SDK "${DFX_ROOT}/AudioUnitSDK")
    if(NOT EXISTS "${VSTGUI}/vstgui_mac.mm" OR NOT EXISTS "${AU_SDK}/include")
        message(FATAL_ERROR "submodules are missing: run 'git submodule update --init --depth 1 vstgui AudioUnitSDK' in ${DFX_ROOT}")
    endif()
    set(MAC_SOURCES
        "${DFX_LIBRARY}/dfxmisc.mm"
        "${DFX_GUI}/dfxguimisc.mm"
        "${DFX_GUI}/dfxgui-fontfactory.mm"
        "${VSTGUI}/vstgui_mac.mm"
        "${VSTGUI}/plugin-bindings/plugguieditor.cpp")
    # ARC for our Objective-C, but not for VSTGUI
    add_compile_options("$<$<COMPILE_LANGUAGE:OBJC,OBJCXX>:-fobjc-arc>")
    set_source_files_properties("${VSTGUI}/vstgui_mac.mm" PROPERTIES COMPILE_OPTIONS -fno-objc-arc)

    # the editor's images and fonts, into a bundle's Resources directory
    function(bufferoverride_resources target resources)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${resources}"
            COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/gui/graphics" "${resources}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${DFX_ROOT}/fonts/dfxpasement9px.ttf" "${DFX_ROOT}/fonts/dfxwetar16px.ttf" "${DFX_LIBRARY}/destroyfx.icns" "${resources}"
            COMMAND "${CMAKE_COMMAND}" -E copy_directory "${DFX_LIBRARY}/en.lproj" "${resources}/en.lproj"
            VERBATIM)
    endfunction()
endif()

if(WIN32)
    if(NOT MINGW OR NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "Windows builds need Clang for MinGW-w64 (MSYS2 CLANG64)")
    endif()
    enable_language(RC)
    # the vstgui submodule is newer and needs Microsoft's compiler, so Windows uses the
    # last release that MinGW can build (SOURCE_SUBDIR: download only, skip its CMake)
    include(FetchContent)
    FetchContent_Declare(vstgui_windows GIT_REPOSITORY https://github.com/steinbergmedia/vstgui
        GIT_TAG vstgui4_14_3 GIT_SHALLOW TRUE GIT_SUBMODULES "" SOURCE_SUBDIR none)
    FetchContent_MakeAvailable(vstgui_windows)
    set(VSTGUI "${vstgui_windows_SOURCE_DIR}/vstgui")
    set_source_files_properties("${VSTGUI}/vstgui_win32.cpp" PROPERTIES
        COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/win32/vstgui-mingw.h")

    # the settings that the Windows CLAP and VST2 share
    function(bufferoverride_windows target)
        target_sources(${target} PRIVATE
            "${DFX_LIBRARY}/dfxmisc.cpp"
            "${DFX_GUI}/dfxgui-fontfactory.cpp"
            "${DFX_GUI}/dfxguimisc.cpp"
            "${VSTGUI}/vstgui_win32.cpp"
            win32/resources.rc)
        # resources.rc names its files relative to win32/
        target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/win32")
        target_compile_definitions(${target} PRIVATE
            WIN32=1 _WIN32_WINNT=0x0A00 NTDDI_VERSION=0x0A000006 TARGET_OS_WIN32=1 UNICODE=1 _UNICODE=1 GetMatchingFonts=GetMatchingFonts_)
        # static, so that no MinGW DLLs are needed beside the plugin
        target_link_options(${target} PRIVATE -static)
        target_link_libraries(${target} PRIVATE opengl32 ole32 shell32 d2d1 d3d11 dcomp dxgi dxguid dwrite shlwapi windowscodecs uuid dwmapi comdlg32 comctl32 imm32)
    endfunction()
endif()

# --- CLAP --------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(clap GIT_REPOSITORY https://github.com/free-audio/clap GIT_TAG 1.2.2 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(clap)

add_library(bufferoverride-clap MODULE ${DSP_SOURCES} "${DFX_LIBRARY}/dfxplugin-clap.cpp")
bufferoverride_common(bufferoverride-clap)
target_compile_definitions(bufferoverride-clap PRIVATE TARGET_API_CLAP=1)
target_link_libraries(bufferoverride-clap PRIVATE clap)
set_target_properties(bufferoverride-clap PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "dfx Buffer Override"
    CXX_VISIBILITY_PRESET hidden)

if(APPLE)
    bufferoverride_gui(bufferoverride-clap)
    target_sources(bufferoverride-clap PRIVATE ${MAC_SOURCES})
    target_compile_definitions(bufferoverride-clap PRIVATE DFX_CLAP_GUI=1 $<$<CONFIG:Debug>:DEBUG=1>)
    foreach(FRAMEWORK Accelerate AppKit Carbon Foundation OpenGL QuartzCore)
        target_link_libraries(bufferoverride-clap PRIVATE "-framework ${FRAMEWORK}")
    endforeach()
    # hosts and clap-validator expect a bundle on macOS
    set_target_properties(bufferoverride-clap PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION clap
        MACOSX_BUNDLE_BUNDLE_NAME "dfx Buffer Override"
        MACOSX_BUNDLE_GUI_IDENTIFIER org.destroyfx.BufferOverride.CLAP
        MACOSX_BUNDLE_BUNDLE_VERSION 3.0.0
        MACOSX_BUNDLE_SHORT_VERSION_STRING 3.0.0)
    set(CLAP_PATH "$<TARGET_BUNDLE_DIR:bufferoverride-clap>")
    bufferoverride_resources(bufferoverride-clap "$<TARGET_BUNDLE_CONTENT_DIR:bufferoverride-clap>/Resources")
    add_custom_command(TARGET bufferoverride-clap POST_BUILD
        COMMAND codesign --force --sign - "${CLAP_PATH}"
        VERBATIM)
else()
    if(WIN32)
        bufferoverride_gui(bufferoverride-clap)
        bufferoverride_windows(bufferoverride-clap)
        target_sources(bufferoverride-clap PRIVATE "${VSTGUI}/plugin-bindings/plugguieditor.cpp")
        target_compile_definitions(bufferoverride-clap PRIVATE DFX_CLAP_GUI=1 $<$<CONFIG:Debug>:DEBUG=1>)
    else()
        target_sources(bufferoverride-clap PRIVATE "${DFX_LIBRARY}/dfxmisc.cpp")
    endif()
    set(CLAP_PATH "$<TARGET_FILE:bufferoverride-clap>")
endif()

enable_testing()
add_executable(smoketest clap/smoketest.c)
target_link_libraries(smoketest PRIVATE clap ${CMAKE_DL_LIBS} m)
add_test(NAME smoke COMMAND smoketest "$<TARGET_FILE:bufferoverride-clap>")
if(APPLE)
    # opens the real editor in a window and writes a screenshot of it
    add_executable(guitest clap/guitest.m)
    target_link_libraries(guitest PRIVATE clap "-framework Cocoa")
    add_test(NAME gui COMMAND guitest "$<TARGET_FILE:bufferoverride-clap>" "${CMAKE_BINARY_DIR}/gui.png")
endif()

# cargo install --git https://github.com/free-audio/clap-validator --locked
find_program(CLAP_VALIDATOR clap-validator HINTS "$ENV{HOME}/.cargo/bin")
if(CLAP_VALIDATOR)
    add_test(NAME clap-validator COMMAND "${CLAP_VALIDATOR}" validate --only-failed "${CLAP_PATH}")
else()
    message(WARNING "clap-validator not found: its test is skipped")
endif()

# --- AUv2 --------------------------------------------------------------------
if(APPLE)
    set(AU_BUNDLE "${CMAKE_BINARY_DIR}/dfx Buffer Override.component")
    add_library(bufferoverride-au MODULE ${DSP_SOURCES} ${MAC_SOURCES}
        "${DFX_LIBRARY}/dfxplugin-audiounit.cpp"
        "${DFX_LIBRARY}/dfx-au-utilities.c"
        "${DFX_LIBRARY}/dfx-au-utilities-preset-files.m"
        "${DFX_GUI}/dfxgui-auviewfactory.mm"
        "${AU_SDK}/src/AudioUnitSDK/ComponentBase.cpp"
        "${AU_SDK}/src/AudioUnitSDK/AUBase.cpp"
        "${AU_SDK}/src/AudioUnitSDK/AUScopeElement.cpp"
        "${AU_SDK}/src/AudioUnitSDK/AUBuffer.cpp"
        "${AU_SDK}/src/AudioUnitSDK/AUBufferAllocator.cpp"
        "${AU_SDK}/src/AudioUnitSDK/AUEffectBase.cpp"
        "${AU_SDK}/src/AudioUnitSDK/AUInputElement.cpp"
        "${AU_SDK}/src/AudioUnitSDK/AUMIDIBase.cpp"
        "${AU_SDK}/src/AudioUnitSDK/AUMIDIEffectBase.cpp"
        "${AU_SDK}/src/AudioUnitSDK/AUOutputElement.cpp"
        "${AU_SDK}/src/AudioUnitSDK/AUPlugInDispatch.cpp")
    bufferoverride_common(bufferoverride-au)
    bufferoverride_gui(bufferoverride-au)
    target_include_directories(bufferoverride-au PRIVATE "${AU_SDK}/include")
    target_compile_definitions(bufferoverride-au PRIVATE TARGET_API_AUDIOUNIT=1)
    target_link_options(bufferoverride-au PRIVATE
        "-Wl,-exported_symbols_list,${CMAKE_CURRENT_SOURCE_DIR}/mac/bufferoverride.exp")
    foreach(FRAMEWORK Accelerate AppKit AudioToolbox AudioUnit Carbon OpenGL QuartzCore)
        target_link_libraries(bufferoverride-au PRIVATE "-framework ${FRAMEWORK}")
    endforeach()
    set_target_properties(bufferoverride-au PROPERTIES PREFIX "" SUFFIX "" OUTPUT_NAME "dfx Buffer Override"
        LIBRARY_OUTPUT_DIRECTORY "${AU_BUNDLE}/Contents/MacOS")

    set(AU_VERSION "3.0.0")
    configure_file(mac/Info.plist.in "${CMAKE_BINARY_DIR}/Info.plist" @ONLY)
    add_custom_command(TARGET bufferoverride-au POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_BINARY_DIR}/Info.plist" "${AU_BUNDLE}/Contents/Info.plist"
        VERBATIM)
    bufferoverride_resources(bufferoverride-au "${AU_BUNDLE}/Contents/Resources")
endif()

# --- VST2 (Windows, optional) ------------------------------------------------
if(WIN32)
    set(VST_SDK "${DFX_ROOT}/vstsdk")
    if(EXISTS "${VST_SDK}/public.sdk/source/vst2.x/audioeffect.cpp")
        add_library(dfx-bufferoverride-64 SHARED ${DSP_SOURCES}
            "${DFX_LIBRARY}/dfxplugin-vst.cpp"
            "${VST_SDK}/public.sdk/source/vst2.x/audioeffect.cpp"
            "${VST_SDK}/public.sdk/source/vst2.x/audioeffectx.cpp"
            "${VST_SDK}/public.sdk/source/vst2.x/vstplugmain.cpp"
            "${VSTGUI}/plugin-bindings/aeffguieditor.cpp")
        bufferoverride_common(dfx-bufferoverride-64)
        bufferoverride_gui(dfx-bufferoverride-64)
        bufferoverride_windows(dfx-bufferoverride-64)
        target_include_directories(dfx-bufferoverride-64 PRIVATE "${VST_SDK}")
        target_compile_definitions(dfx-bufferoverride-64 PRIVATE TARGET_API_VST=1 NDEBUG=1)
        target_compile_options(dfx-bufferoverride-64 PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-m64;-Wall;-Wno-unknown-pragmas;-O2>")
        target_link_options(dfx-bufferoverride-64 PRIVATE -mwindows -s)
        set_target_properties(dfx-bufferoverride-64 PROPERTIES PREFIX "" SUFFIX ".dll")
    else()
        message(STATUS "VST2 skipped: no VST 2 SDK in ${VST_SDK} (see its README)")
    endif()
endif()
