cmake_minimum_required(VERSION 3.20)
if(CMAKE_HOST_APPLE)
    set(CMAKE_OSX_ARCHITECTURES arm64)
    set(CMAKE_OSX_DEPLOYMENT_TARGET 12.0)
endif()
project(BufferOverride LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(DFX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

if(APPLE)
    enable_language(OBJC OBJCXX)
    set(AU_SDK "${DFX_ROOT}/AudioUnitSDK")
    set(VSTGUI "${DFX_ROOT}/vstgui/vstgui")
    set(AU_BUNDLE "${CMAKE_BINARY_DIR}/dfx Buffer Override.component")

    add_library(bufferoverride-au MODULE
        "${DFX_ROOT}/dfx-library/dfxplugin.cpp"
        "${DFX_ROOT}/dfx-library/dfxplugin-audiounit.cpp"
        "${DFX_ROOT}/dfx-library/dfxparameter.cpp"
        "${DFX_ROOT}/dfx-library/dfxmisc.mm"
        "${DFX_ROOT}/dfx-library/dfx-au-utilities.c"
        "${DFX_ROOT}/dfx-library/dfx-au-utilities-preset-files.m"
        "${DFX_ROOT}/dfx-library/dfxenvelope.cpp"
        "${DFX_ROOT}/dfx-library/dfxmidi.cpp"
        "${DFX_ROOT}/dfx-library/dfxsettings.cpp"
        "${DFX_ROOT}/dfx-library/temporatetable.cpp"
        "${DFX_ROOT}/dfx-library/iirfilter.cpp"
        "${DFX_ROOT}/dfx-library/lfo.cpp"
        "${DFX_ROOT}/dfxgui/dfxguieditor.cpp"
        "${DFX_ROOT}/dfxgui/dfxguibutton.cpp"
        "${DFX_ROOT}/dfxgui/dfxguitextdisplay.cpp"
        "${DFX_ROOT}/dfxgui/dfxguislider.cpp"
        "${DFX_ROOT}/dfxgui/dfxguidialog.cpp"
        "${DFX_ROOT}/dfxgui/dfxguicontrol.cpp"
        "${DFX_ROOT}/dfxgui/dfxguimisc.mm"
        "${DFX_ROOT}/dfxgui/dfxgui-fontfactory.mm"
        "${DFX_ROOT}/dfxgui/dfxgui-auviewfactory.mm"
        "${VSTGUI}/vstgui_mac.mm"
        "${VSTGUI}/plugin-bindings/plugguieditor.cpp"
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
        "${AU_SDK}/src/AudioUnitSDK/AUPlugInDispatch.cpp"
        "${DFX_ROOT}/bufferoverride/bufferoverrideformalities.cpp"
        "${DFX_ROOT}/bufferoverride/bufferoverridemidi.cpp"
        "${DFX_ROOT}/bufferoverride/bufferoverrideprocess.cpp"
        "${DFX_ROOT}/bufferoverride/gui/bufferoverrideeditor.cpp"
        "${DFX_ROOT}/bufferoverride/gui/bufferoverrideview.cpp"
    )

    target_include_directories(bufferoverride-au PRIVATE
        "${DFX_ROOT}/bufferoverride"
        "${DFX_ROOT}/dfx-library"
        "${DFX_ROOT}/dfxgui"
        "${AU_SDK}/include"
        "${VSTGUI}"
        "${VSTGUI}/plugin-bindings"
    )
    target_compile_definitions(bufferoverride-au PRIVATE
        TARGET_API_AUDIOUNIT=1 VSTGUI_ENABLE_DEPRECATED_METHODS=0
    )
    target_compile_options(bufferoverride-au PRIVATE
        -include "${DFX_ROOT}/bufferoverride/bufferoverridedef.h"
        "$<$<OR:$<COMPILE_LANGUAGE:OBJC>,$<COMPILE_LANGUAGE:OBJCXX>>:-fobjc-arc>"
    )
    set_source_files_properties("${VSTGUI}/vstgui_mac.mm" PROPERTIES COMPILE_OPTIONS -fno-objc-arc)
    target_link_options(bufferoverride-au PRIVATE
        "-Wl,-exported_symbols_list,${DFX_ROOT}/bufferoverride/mac/bufferoverride.exp"
    )
    foreach(FRAMEWORK Accelerate AppKit AudioToolbox AudioUnit Carbon OpenGL QuartzCore)
        find_library(${FRAMEWORK}_FRAMEWORK ${FRAMEWORK} REQUIRED)
        target_link_libraries(bufferoverride-au PRIVATE "${${FRAMEWORK}_FRAMEWORK}")
    endforeach()
    set_target_properties(bufferoverride-au PROPERTIES
        PREFIX ""
        SUFFIX ""
        OUTPUT_NAME "dfx Buffer Override"
        LIBRARY_OUTPUT_DIRECTORY "${AU_BUNDLE}/Contents/MacOS"
    )

    set(AU_VERSION "3.0.0")
    configure_file("${DFX_ROOT}/bufferoverride/mac/Info.plist.in" "${CMAKE_BINARY_DIR}/Info.plist" @ONLY)
    add_custom_command(TARGET bufferoverride-au POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${AU_BUNDLE}/Contents/Resources"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_BINARY_DIR}/Info.plist" "${AU_BUNDLE}/Contents/Info.plist"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${DFX_ROOT}/bufferoverride/gui/graphics" "${AU_BUNDLE}/Contents/Resources"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${DFX_ROOT}/fonts/dfxpasement9px.ttf" "${AU_BUNDLE}/Contents/Resources/dfxpasement9px.ttf"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${DFX_ROOT}/fonts/dfxwetar16px.ttf" "${AU_BUNDLE}/Contents/Resources/dfxwetar16px.ttf"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${DFX_ROOT}/dfx-library/destroyfx.icns" "${AU_BUNDLE}/Contents/Resources/destroyfx.icns"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${DFX_ROOT}/dfx-library/en.lproj" "${AU_BUNDLE}/Contents/Resources/en.lproj"
        VERBATIM
    )
    return()
endif()

if(WIN32)
    enable_language(RC)
endif()

set(DFX_LIBRARY "${DFX_ROOT}/dfx-library")
set(VST_SDK "${DFX_ROOT}/vstsdk")
set(DFX_GUI "${DFX_ROOT}/dfxgui")
set(VSTGUI "${DFX_ROOT}/vstgui/vstgui")

add_library(dfx-bufferoverride-64 SHARED
    "${DFX_LIBRARY}/dfxplugin.cpp"
    "${DFX_LIBRARY}/dfxplugin-vst.cpp"
    "${DFX_LIBRARY}/dfxmisc.cpp"
    "${DFX_LIBRARY}/temporatetable.cpp"
    "${DFX_LIBRARY}/dfxsettings.cpp"
    "${DFX_LIBRARY}/dfxparameter.cpp"
    "${DFX_LIBRARY}/dfxmidi.cpp"
    "${DFX_LIBRARY}/dfxenvelope.cpp"
    "${DFX_LIBRARY}/iirfilter.cpp"
    "${DFX_LIBRARY}/lfo.cpp"
    "${VST_SDK}/public.sdk/source/vst2.x/audioeffect.cpp"
    "${VST_SDK}/public.sdk/source/vst2.x/audioeffectx.cpp"
    "${VST_SDK}/public.sdk/source/vst2.x/vstplugmain.cpp"
    "${VSTGUI}/vstgui_win32.cpp"
    "${VSTGUI}/plugin-bindings/aeffguieditor.cpp"
    "${DFX_GUI}/dfxguieditor.cpp"
    "${DFX_GUI}/dfxgui-fontfactory.cpp"
    "${DFX_GUI}/dfxguitextdisplay.cpp"
    "${DFX_GUI}/dfxguibutton.cpp"
    "${DFX_GUI}/dfxguislider.cpp"
    "${DFX_GUI}/dfxguidialog.cpp"
    "${DFX_GUI}/dfxguimisc.cpp"
    "${DFX_GUI}/dfxguicontrol.cpp"
    "../bufferoverrideprocess.cpp"
    "../bufferoverrideformalities.cpp"
    "../bufferoverridemidi.cpp"
    "../gui/bufferoverrideeditor.cpp"
    "../gui/bufferoverrideview.cpp"
    resources.rc
)

target_include_directories(dfx-bufferoverride-64 PRIVATE
    ..
    "${DFX_LIBRARY}"
    "${VST_SDK}"
    "${DFX_GUI}"
    "${VSTGUI}"
    "${VSTGUI}/plugin-bindings"
)

target_compile_definitions(dfx-bufferoverride-64 PRIVATE
    WIN32=1
    _WIN32_WINNT=0x0601
    TARGET_OS_WIN32=1
    TARGET_API_VST=1
    VSTGUI_ENABLE_DEPRECATED_METHODS=0
    NDEBUG=1
    GetMatchingFonts=GetMatchingFonts_
)

if(MINGW)
    set_source_files_properties("${VSTGUI}/vstgui_win32.cpp" PROPERTIES
        COMPILE_OPTIONS "-Wno-sign-compare;-Wno-multichar;-Wno-unused-variable"
    )
    target_compile_options(dfx-bufferoverride-64 PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-m64;-Wall;-Wno-unknown-pragmas;-O2;-include>
        $<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/../bufferoverridedef.h>
    )
    target_link_options(dfx-bufferoverride-64 PRIVATE -mwindows -static-libgcc -static-libstdc++ -s)
    target_link_libraries(dfx-bufferoverride-64 PRIVATE winpthread)
elseif(MSVC)
    target_compile_options(dfx-bufferoverride-64 PRIVATE /W3 /O2 "/FI${CMAKE_CURRENT_SOURCE_DIR}/../bufferoverridedef.h")
    target_link_options(dfx-bufferoverride-64 PRIVATE /SUBSYSTEM:WINDOWS)
else()
    message(FATAL_ERROR "Use Visual Studio or MinGW to build the Windows VST")
endif()

target_link_libraries(dfx-bufferoverride-64 PRIVATE
    opengl32 ole32 d2d1 dwrite shlwapi windowscodecs uuid dwmapi
)
set_target_properties(dfx-bufferoverride-64 PROPERTIES PREFIX "" SUFFIX ".dll")
