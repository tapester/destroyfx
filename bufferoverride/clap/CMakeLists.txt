# CLAP build of Buffer Override. Requires Clang. The GUI is macOS only and needs the vstgui submodule:
#   git submodule update --init --depth 1 vstgui
# From this directory (presets: linux-debug, linux-release, macos-debug, macos-release):
#   cmake --preset linux-release && cmake --build --preset linux-release && ctest --preset linux-release
# (the same with macos-* presets). ctest also runs clap-validator if installed.
# The Linux presets need Clang 20 with libc++.
cmake_minimum_required(VERSION 3.20)
if(CMAKE_HOST_APPLE)
    set(CMAKE_OSX_ARCHITECTURES arm64)
    set(CMAKE_OSX_DEPLOYMENT_TARGET 13.3)
endif()
project(BufferOverrideCLAP LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(clap GIT_REPOSITORY https://github.com/free-audio/clap GIT_TAG 1.2.2 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(clap)

get_filename_component(DFX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

add_library(bufferoverride-clap MODULE
    "${DFX_ROOT}/dfx-library/dfxplugin.cpp"
    "${DFX_ROOT}/dfx-library/dfxplugin-clap.cpp"
    "${DFX_ROOT}/dfx-library/dfxparameter.cpp"
    "${DFX_ROOT}/dfx-library/dfxsettings.cpp"
    "${DFX_ROOT}/dfx-library/dfxmidi.cpp"
    "${DFX_ROOT}/dfx-library/dfxenvelope.cpp"
    "${DFX_ROOT}/dfx-library/temporatetable.cpp"
    "${DFX_ROOT}/dfx-library/iirfilter.cpp"
    "${DFX_ROOT}/dfx-library/lfo.cpp"
    "${DFX_ROOT}/bufferoverride/bufferoverrideformalities.cpp"
    "${DFX_ROOT}/bufferoverride/bufferoverridemidi.cpp"
    "${DFX_ROOT}/bufferoverride/bufferoverrideprocess.cpp"
)
if(APPLE)
    set(CMAKE_OBJCXX_STANDARD 23)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    enable_language(OBJCXX)
    set(VSTGUI "${DFX_ROOT}/vstgui/vstgui")
    if(NOT EXISTS "${VSTGUI}/vstgui_mac.mm")
        message(FATAL_ERROR "vstgui is missing: run 'git submodule update --init --depth 1 vstgui' in ${DFX_ROOT}")
    endif()
    set(ARC_SOURCES
        "${DFX_ROOT}/dfx-library/dfxmisc.mm"
        "${DFX_ROOT}/dfxgui/dfxguimisc.mm"
        "${DFX_ROOT}/dfxgui/dfxgui-fontfactory.mm")
    set_source_files_properties(${ARC_SOURCES} PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_sources(bufferoverride-clap PRIVATE ${ARC_SOURCES}
        "${DFX_ROOT}/dfxgui/dfxguieditor.cpp"
        "${DFX_ROOT}/dfxgui/dfxguibutton.cpp"
        "${DFX_ROOT}/dfxgui/dfxguitextdisplay.cpp"
        "${DFX_ROOT}/dfxgui/dfxguislider.cpp"
        "${DFX_ROOT}/dfxgui/dfxguidialog.cpp"
        "${DFX_ROOT}/dfxgui/dfxguicontrol.cpp"
        "${DFX_ROOT}/bufferoverride/gui/bufferoverrideeditor.cpp"
        "${DFX_ROOT}/bufferoverride/gui/bufferoverrideview.cpp"
        "${VSTGUI}/vstgui_mac.mm"
        "${VSTGUI}/plugin-bindings/plugguieditor.cpp")
    target_include_directories(bufferoverride-clap PRIVATE "${DFX_ROOT}/dfxgui" "${VSTGUI}" "${VSTGUI}/plugin-bindings")
    target_compile_definitions(bufferoverride-clap PRIVATE
        DFX_CLAP_GUI=1 VSTGUI_ENABLE_DEPRECATED_METHODS=0 $<$<CONFIG:Debug>:DEBUG=1>)
    foreach(FRAMEWORK Accelerate AppKit Carbon Foundation OpenGL QuartzCore)
        target_link_libraries(bufferoverride-clap PRIVATE "-framework ${FRAMEWORK}")
    endforeach()
else()
    target_sources(bufferoverride-clap PRIVATE "${DFX_ROOT}/dfx-library/dfxmisc.cpp")
endif()

target_include_directories(bufferoverride-clap PRIVATE "${DFX_ROOT}/bufferoverride" "${DFX_ROOT}/dfx-library")
target_compile_definitions(bufferoverride-clap PRIVATE TARGET_API_CLAP=1)
target_compile_options(bufferoverride-clap PRIVATE -include "${DFX_ROOT}/bufferoverride/bufferoverridedef.h")
target_link_libraries(bufferoverride-clap PRIVATE clap)
set_target_properties(bufferoverride-clap PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "dfx Buffer Override"
    CXX_VISIBILITY_PRESET hidden)
if(APPLE)
    # hosts and clap-validator expect a bundle on macOS
    set_target_properties(bufferoverride-clap PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION clap
        MACOSX_BUNDLE_BUNDLE_NAME "dfx Buffer Override"
        MACOSX_BUNDLE_GUI_IDENTIFIER org.destroyfx.BufferOverride.CLAP
        MACOSX_BUNDLE_BUNDLE_VERSION 3.0.0
        MACOSX_BUNDLE_SHORT_VERSION_STRING 3.0.0)
    set(CLAP_PATH "$<TARGET_BUNDLE_DIR:bufferoverride-clap>")
    set(RESOURCES "$<TARGET_BUNDLE_CONTENT_DIR:bufferoverride-clap>/Resources")
    add_custom_command(TARGET bufferoverride-clap POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${RESOURCES}"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${DFX_ROOT}/bufferoverride/gui/graphics" "${RESOURCES}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${DFX_ROOT}/fonts/dfxpasement9px.ttf" "${DFX_ROOT}/fonts/dfxwetar16px.ttf" "${DFX_ROOT}/dfx-library/destroyfx.icns" "${RESOURCES}"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${DFX_ROOT}/dfx-library/en.lproj" "${RESOURCES}/en.lproj"
        COMMAND codesign --force --sign - "${CLAP_PATH}"
        VERBATIM)
else()
    set(CLAP_PATH "$<TARGET_FILE:bufferoverride-clap>")
endif()

if(UNIX)
    enable_testing()
    add_executable(smoketest smoketest.c)
    target_link_libraries(smoketest PRIVATE clap ${CMAKE_DL_LIBS} m)
    add_test(NAME smoke COMMAND smoketest "$<TARGET_FILE:bufferoverride-clap>")
    if(APPLE)
        # opens the real editor in a window and writes a screenshot of it
        add_executable(guitest guitest.m)
        target_compile_options(guitest PRIVATE -fobjc-arc)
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
endif()
