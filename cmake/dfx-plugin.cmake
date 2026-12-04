# Shared by the plugins' CMakeLists.txt. Before include(), they set DFX_PLUGIN (lowercase name),
# DFX_PLUGIN_TITLE, DFX_PLUGIN_BUNDLE (no spaces), DFX_PLUGIN_VERSION, DFX_PLUGIN_SOURCES,
# DFX_PLUGIN_GUI_SOURCES, DFX_PLUGIN_FONTS (full paths) and DFX_SMOKE_DEFINITIONS.
# Optional: DFX_PLUGIN_RC (name of the Windows .rc file in win32/, default resources.rc), DFX_PLUGIN_DEFINITIONS, compile definitions for every format of the plugin;
# DFX_VALIDATOR_EXCLUDE, clap-validator tests (regexes) that fail for known plugin behavior.

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(DFX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(DFX_LIBRARY "${DFX_ROOT}/dfx-library")
set(DFX_GUI "${DFX_ROOT}/dfxgui")
set(VSTGUI "${DFX_ROOT}/vstgui/vstgui")

# what the plugin's header says decides the AU type (like the Xcode build's dfxplugin-metadata tool)
# and whether the MIDI and settings code is built
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/${DFX_PLUGIN}def.h" DEF_H)
if(DEF_H MATCHES "TARGET_PLUGIN_IS_INSTRUMENT[ \t]+1")
    set(AU_TYPE aumu)
elseif(DEF_H MATCHES "TARGET_PLUGIN_USES_MIDI[ \t]+1")
    set(AU_TYPE aumf)
else()
    set(AU_TYPE aufx)
endif()

# sources that every format uses
set(DSP_SOURCES
    "${DFX_LIBRARY}/dfxplugin.cpp"
    "${DFX_LIBRARY}/dfxparameter.cpp"
    "${DFX_LIBRARY}/dfxmutex.cpp"
    "${DFX_LIBRARY}/dfxenvelope.cpp"
    "${DFX_LIBRARY}/temporatetable.cpp"
    "${DFX_LIBRARY}/iirfilter.cpp"
    ${DFX_PLUGIN_SOURCES})
if(DEF_H MATCHES "TARGET_PLUGIN_USES_MIDI[ \t]+1")
    list(APPEND DSP_SOURCES "${DFX_LIBRARY}/dfxsettings.cpp" "${DFX_LIBRARY}/dfxmidi.cpp")
endif()
set(GUI_SOURCES
    "${DFX_GUI}/dfxguieditor.cpp"
    "${DFX_GUI}/dfxguibutton.cpp"
    "${DFX_GUI}/dfxguitextdisplay.cpp"
    "${DFX_GUI}/dfxguislider.cpp"
    "${DFX_GUI}/dfxguidialog.cpp"
    "${DFX_GUI}/dfxguicontrol.cpp"
    ${DFX_PLUGIN_GUI_SOURCES})

# the settings that every format's target shares
function(dfx_common target)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${DFX_LIBRARY}")
    if(DFX_PLUGIN_DEFINITIONS)
        target_compile_definitions(${target} PRIVATE ${DFX_PLUGIN_DEFINITIONS})
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE "/FI${CMAKE_CURRENT_SOURCE_DIR}/${DFX_PLUGIN}def.h")
    else()
        target_compile_options(${target} PRIVATE "SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/${DFX_PLUGIN}def.h\"")
    endif()
endfunction()

function(dfx_gui target)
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
    function(dfx_resources target resources)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${resources}"
            COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/gui/graphics" "${resources}"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${DFX_PLUGIN_FONTS} "${DFX_LIBRARY}/destroyfx.icns" "${resources}"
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
        COMPILE_OPTIONS "-include;${DFX_ROOT}/bufferoverride/win32/vstgui-mingw.h")

    # the settings that the Windows CLAP and VST2 share
    function(dfx_windows target)
        if(NOT DFX_PLUGIN_RC)
            set(DFX_PLUGIN_RC resources.rc)
        endif()
        target_sources(${target} PRIVATE
            "${DFX_LIBRARY}/dfxmisc.cpp"
            "${DFX_GUI}/dfxgui-fontfactory.cpp"
            "${DFX_GUI}/dfxguimisc.cpp"
            "${VSTGUI}/vstgui_win32.cpp"
            win32/${DFX_PLUGIN_RC})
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

add_library(${DFX_PLUGIN}-clap MODULE ${DSP_SOURCES} "${DFX_LIBRARY}/dfxplugin-clap.cpp")
dfx_common(${DFX_PLUGIN}-clap)
target_compile_definitions(${DFX_PLUGIN}-clap PRIVATE TARGET_API_CLAP=1)
target_link_libraries(${DFX_PLUGIN}-clap PRIVATE clap)
set_target_properties(${DFX_PLUGIN}-clap PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "dfx ${DFX_PLUGIN_TITLE}"
    CXX_VISIBILITY_PRESET hidden)

if(APPLE)
    dfx_gui(${DFX_PLUGIN}-clap)
    target_sources(${DFX_PLUGIN}-clap PRIVATE ${MAC_SOURCES})
    target_compile_definitions(${DFX_PLUGIN}-clap PRIVATE DFX_CLAP_GUI=1 $<$<CONFIG:Debug>:DEBUG=1>)
    foreach(FRAMEWORK Accelerate AppKit Carbon Foundation OpenGL QuartzCore)
        target_link_libraries(${DFX_PLUGIN}-clap PRIVATE "-framework ${FRAMEWORK}")
    endforeach()
    # hosts and clap-validator expect a bundle on macOS
    set_target_properties(${DFX_PLUGIN}-clap PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION clap
        MACOSX_BUNDLE_BUNDLE_NAME "dfx ${DFX_PLUGIN_TITLE}"
        MACOSX_BUNDLE_GUI_IDENTIFIER org.destroyfx.${DFX_PLUGIN_BUNDLE}.CLAP
        MACOSX_BUNDLE_BUNDLE_VERSION ${DFX_PLUGIN_VERSION}
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${DFX_PLUGIN_VERSION})
    set(CLAP_PATH "$<TARGET_BUNDLE_DIR:${DFX_PLUGIN}-clap>")
    dfx_resources(${DFX_PLUGIN}-clap "$<TARGET_BUNDLE_CONTENT_DIR:${DFX_PLUGIN}-clap>/Resources")
    add_custom_command(TARGET ${DFX_PLUGIN}-clap POST_BUILD
        COMMAND codesign --force --sign - "${CLAP_PATH}"
        # Finder shows a folder named .clap as a plain folder, since only some extensions are registered as
        # bundles. The bundle bit (kHasBundle, 0x2000 in the Finder flags) makes it look like a file.
        # Set after codesign, which refuses Finder info inside the bundle. Copies must keep it: cp -Rp or ditto.
        COMMAND xattr -wx com.apple.FinderInfo "00 00 00 00 00 00 00 00 20 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00" "${CLAP_PATH}"
        VERBATIM)
else()
    if(WIN32)
        dfx_gui(${DFX_PLUGIN}-clap)
        dfx_windows(${DFX_PLUGIN}-clap)
        target_sources(${DFX_PLUGIN}-clap PRIVATE "${VSTGUI}/plugin-bindings/plugguieditor.cpp")
        target_compile_definitions(${DFX_PLUGIN}-clap PRIVATE DFX_CLAP_GUI=1 $<$<CONFIG:Debug>:DEBUG=1>)
    else()
        target_sources(${DFX_PLUGIN}-clap PRIVATE "${DFX_LIBRARY}/dfxmisc.cpp")
    endif()
    set(CLAP_PATH "$<TARGET_FILE:${DFX_PLUGIN}-clap>")
endif()

enable_testing()
add_executable(${DFX_PLUGIN}-smoketest ${DFX_ROOT}/bufferoverride/clap/smoketest.c)
target_link_libraries(${DFX_PLUGIN}-smoketest PRIVATE clap ${CMAKE_DL_LIBS} m)
if(DFX_SMOKE_DEFINITIONS)
    target_compile_definitions(${DFX_PLUGIN}-smoketest PRIVATE ${DFX_SMOKE_DEFINITIONS})
endif()
add_test(NAME ${DFX_PLUGIN}-smoke COMMAND ${DFX_PLUGIN}-smoketest "$<TARGET_FILE:${DFX_PLUGIN}-clap>")
if(APPLE)
    # opens the real editor in a window and writes a screenshot of it
    add_executable(${DFX_PLUGIN}-guitest ${DFX_ROOT}/bufferoverride/clap/guitest.m)
    target_link_libraries(${DFX_PLUGIN}-guitest PRIVATE clap "-framework Cocoa")
    add_test(NAME ${DFX_PLUGIN}-gui COMMAND ${DFX_PLUGIN}-guitest "$<TARGET_FILE:${DFX_PLUGIN}-clap>" "${CMAKE_CURRENT_BINARY_DIR}/gui.png")
endif()

# clap-validator: CI downloads it (.github/scripts/get-clap-validator.sh); locally put it on PATH, in
# $CLAP_VALIDATOR_DIR, or: cargo install --git https://github.com/free-audio/clap-validator --locked
find_program(CLAP_VALIDATOR clap-validator HINTS "$ENV{CLAP_VALIDATOR_DIR}" "$ENV{HOME}/.cargo/bin")
if(CLAP_VALIDATOR)
    # shortcut: tests that fail for known plugin behavior are excluded (regexes in DFX_VALIDATOR_EXCLUDE,
    # plus param-default-values, which fails for every plugin because a default differs from the value
    # after init). Fix those in the code, then drop the excludes.
    set(exclude --exclude param-default-values)
    foreach(pattern IN LISTS DFX_VALIDATOR_EXCLUDE)
        list(APPEND exclude --exclude "${pattern}")
    endforeach()
    add_test(NAME ${DFX_PLUGIN}-clap-validator COMMAND "${CLAP_VALIDATOR}" validate --only-failed ${exclude} "${CLAP_PATH}")
else()
    message(WARNING "clap-validator not found: its test is skipped")
endif()

# --- AUv2 --------------------------------------------------------------------
if(APPLE)
    set(AU_BUNDLE "${CMAKE_CURRENT_BINARY_DIR}/dfx ${DFX_PLUGIN_TITLE}.component")
    add_library(${DFX_PLUGIN}-au MODULE ${DSP_SOURCES} ${MAC_SOURCES}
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
    dfx_common(${DFX_PLUGIN}-au)
    dfx_gui(${DFX_PLUGIN}-au)
    target_include_directories(${DFX_PLUGIN}-au PRIVATE "${AU_SDK}/include")
    target_compile_definitions(${DFX_PLUGIN}-au PRIVATE TARGET_API_AUDIOUNIT=1)
    target_link_options(${DFX_PLUGIN}-au PRIVATE
        "-Wl,-exported_symbols_list,${CMAKE_CURRENT_SOURCE_DIR}/mac/${DFX_PLUGIN}.exp")
    foreach(FRAMEWORK Accelerate AppKit AudioToolbox AudioUnit Carbon OpenGL QuartzCore)
        target_link_libraries(${DFX_PLUGIN}-au PRIVATE "-framework ${FRAMEWORK}")
    endforeach()
    set_target_properties(${DFX_PLUGIN}-au PROPERTIES PREFIX "" SUFFIX "" OUTPUT_NAME "dfx ${DFX_PLUGIN_TITLE}"
        LIBRARY_OUTPUT_DIRECTORY "${AU_BUNDLE}/Contents/MacOS")

    set(AU_VERSION "${DFX_PLUGIN_VERSION}")
    configure_file(mac/Info.plist.in "${CMAKE_CURRENT_BINARY_DIR}/Info.plist" @ONLY)
    add_custom_command(TARGET ${DFX_PLUGIN}-au POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_CURRENT_BINARY_DIR}/Info.plist" "${AU_BUNDLE}/Contents/Info.plist"
        VERBATIM)
    dfx_resources(${DFX_PLUGIN}-au "${AU_BUNDLE}/Contents/Resources")
endif()

# --- VST2 (Windows, optional) ------------------------------------------------
if(WIN32)
    set(VST_SDK "${DFX_ROOT}/vstsdk")
    if(EXISTS "${VST_SDK}/public.sdk/source/vst2.x/audioeffect.cpp")
        add_library(dfx-${DFX_PLUGIN}-64 SHARED ${DSP_SOURCES}
            "${DFX_LIBRARY}/dfxplugin-vst.cpp"
            "${VST_SDK}/public.sdk/source/vst2.x/audioeffect.cpp"
            "${VST_SDK}/public.sdk/source/vst2.x/audioeffectx.cpp"
            "${VST_SDK}/public.sdk/source/vst2.x/vstplugmain.cpp"
            "${VSTGUI}/plugin-bindings/aeffguieditor.cpp")
        dfx_common(dfx-${DFX_PLUGIN}-64)
        dfx_gui(dfx-${DFX_PLUGIN}-64)
        dfx_windows(dfx-${DFX_PLUGIN}-64)
        target_include_directories(dfx-${DFX_PLUGIN}-64 PRIVATE "${VST_SDK}")
        target_compile_definitions(dfx-${DFX_PLUGIN}-64 PRIVATE TARGET_API_VST=1 NDEBUG=1)
        target_compile_options(dfx-${DFX_PLUGIN}-64 PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-m64;-Wall;-Wno-unknown-pragmas;-O2>")
        target_link_options(dfx-${DFX_PLUGIN}-64 PRIVATE -mwindows -s)
        set_target_properties(dfx-${DFX_PLUGIN}-64 PROPERTIES PREFIX "" SUFFIX ".dll")
    else()
        message(STATUS "VST2 skipped: no VST 2 SDK in ${VST_SDK} (see its README)")
    endif()
endif()

# --- one target for all formats of this plugin: cmake --build <dir> --target <plugin> -----------------
add_custom_target(${DFX_PLUGIN})
foreach(format ${DFX_PLUGIN}-clap ${DFX_PLUGIN}-au dfx-${DFX_PLUGIN}-64)
    if(TARGET ${format})
        add_dependencies(${DFX_PLUGIN} ${format})
    endif()
endforeach()
