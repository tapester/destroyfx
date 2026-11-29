# CLAP build of Buffer Override (no GUI yet). Requires Clang.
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
    target_sources(bufferoverride-clap PRIVATE "${DFX_ROOT}/dfx-library/dfxmisc.mm")
    set_source_files_properties("${DFX_ROOT}/dfx-library/dfxmisc.mm" PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_link_libraries(bufferoverride-clap PRIVATE "-framework Foundation" "-framework Accelerate")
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
else()
    set(CLAP_PATH "$<TARGET_FILE:bufferoverride-clap>")
endif()

if(UNIX)
    enable_testing()
    add_executable(smoketest smoketest.c)
    target_link_libraries(smoketest PRIVATE clap ${CMAKE_DL_LIBS} m)
    add_test(NAME smoke COMMAND smoketest "$<TARGET_FILE:bufferoverride-clap>")

    # cargo install --git https://github.com/free-audio/clap-validator --locked
    find_program(CLAP_VALIDATOR clap-validator HINTS "$ENV{HOME}/.cargo/bin")
    if(CLAP_VALIDATOR)
        add_test(NAME clap-validator COMMAND "${CLAP_VALIDATOR}" validate --only-failed "${CLAP_PATH}")
    else()
        message(WARNING "clap-validator not found: its test is skipped")
    endif()
endif()
