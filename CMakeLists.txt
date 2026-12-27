# OpenAM-SP - the plugin (VST3; AU on the Mac; LV2 on Linux) and the standalone app, with JUCE 8.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --config Release
# JUCE comes from GitHub (or -DOPENAMSP_JUCE_DIR=/path/to/JUCE).
cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

file(STRINGS VERSION OPENAMSP_VERSION LIMIT_COUNT 1)
project(OpenAMSP VERSION ${OPENAMSP_VERSION} LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/Zc:lambda)
endif()

set(OPENAMSP_JUCE_DIR "" CACHE PATH "a JUCE checkout (empty: from GitHub)")
set(OPENAMSP_FORMATS "" CACHE STRING "the formats (empty: VST3 and Standalone; AU on the Mac, LV2 on Linux)")
if(OPENAMSP_JUCE_DIR)
    add_subdirectory(${OPENAMSP_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.9
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

if(OPENAMSP_FORMATS)
    set(FORMATS ${OPENAMSP_FORMATS})
else()
    set(FORMATS VST3 Standalone)
    if(APPLE)
        list(APPEND FORMATS AU)
    elseif(UNIX)
        list(APPEND FORMATS LV2)
    endif()
endif()

juce_add_plugin(OpenAMSP
    PRODUCT_NAME "OpenAM-SP"
    COMPANY_NAME "Alan Marcero"
    BUNDLE_ID "com.alanmarcero.openamsp"
    PLUGIN_MANUFACTURER_CODE Amrc
    PLUGIN_CODE Oasp
    FORMATS ${FORMATS}
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    LV2URI "https://github.com/alanmarcero/OpenAM-SP"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png"
    MICROPHONE_PERMISSION_ENABLED FALSE)

juce_add_binary_data(OpenAMSPData SOURCES
    fonts/FiraSans-SemiBold.ttf
    fonts/Jost-Medium.ttf
    fonts/Jost-SemiBold.ttf
    fonts/Jost-Bold.ttf
    presets/Alan-M_Slim_Phatty_Rev1.syx)

set(OPENAMSP_SOURCES
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/ui/Look.cpp
    dsp/Engine.cpp
    dsp/Params.cpp
    dsp/sysex.c)

target_sources(OpenAMSP PRIVATE ${OPENAMSP_SOURCES})

target_include_directories(OpenAMSP PRIVATE dsp src)

target_compile_definitions(OpenAMSP PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries(OpenAMSP
    PRIVATE
        OpenAMSPData
        juce::juce_audio_utils
        $<$<PLATFORM_ID:Linux>:atomic>
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/OpenAMSuite.cmake")
openam_configure_audio_drivers(OpenAMSP)
openam_attach_low_latency_standalone(OpenAMSP "${CMAKE_CURRENT_SOURCE_DIR}/src/suite/LowLatencyStandaloneApp.cpp")
openam_add_clap_target(OpenAMSP "com.alanmarcero.openamsp" instrument synthesizer analog mono stereo)
openam_sign_macos_bundles(OpenAMSP)

# The host check and a picture of the editor, without a window (tools/snapshot.cpp): -DOPENAMSP_SNAPSHOT=ON
option(OPENAMSP_SNAPSHOT "build OpenAmSpShot" OFF)
if(OPENAMSP_SNAPSHOT)
    juce_add_console_app(OpenAmSpShot PRODUCT_NAME "OpenAmSpShot")
    target_sources(OpenAmSpShot PRIVATE tools/snapshot.cpp ${OPENAMSP_SOURCES})
    target_include_directories(OpenAmSpShot PRIVATE dsp src)
    target_compile_definitions(OpenAmSpShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        JucePlugin_Build_Standalone=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_VersionString="${OPENAMSP_VERSION}")
    target_link_libraries(OpenAmSpShot PRIVATE OpenAMSPData juce::juce_audio_utils $<$<PLATFORM_ID:Linux>:atomic> juce::juce_recommended_config_flags)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(openamsp_sysex_test tests/sysex_test.c dsp/sysex.c)
    add_test(NAME openamsp_sysex_test COMMAND openamsp_sysex_test "${CMAKE_CURRENT_SOURCE_DIR}/presets/Alan-M_Slim_Phatty_Rev1.syx")

    add_executable(openamsp_engine_tests tests/engine_tests.cpp dsp/Engine.cpp dsp/Params.cpp dsp/sysex.c)
    target_include_directories(openamsp_engine_tests PRIVATE dsp)
    add_test(NAME openamsp_engine_tests COMMAND openamsp_engine_tests "${CMAKE_CURRENT_SOURCE_DIR}/presets/Alan-M_Slim_Phatty_Rev1.syx")

    if(OPENAMSP_SNAPSHOT)
        add_test(NAME openamsp_host_shot COMMAND OpenAmSpShot "${CMAKE_BINARY_DIR}/openamsp_ctest_shot.png" 0.75)
    endif()
endif()

# The calibration recording compared with the plugin's render (tools/compare.cpp): -DOPENAMSP_COMPARE=ON
option(OPENAMSP_COMPARE "build OpenAmSpCompare" OFF)
if(OPENAMSP_COMPARE)
    juce_add_console_app(OpenAmSpCompare PRODUCT_NAME "OpenAmSpCompare")
    target_sources(OpenAmSpCompare PRIVATE tools/compare.cpp ${OPENAMSP_SOURCES})
    target_include_directories(OpenAmSpCompare PRIVATE dsp src)
    target_compile_definitions(OpenAmSpCompare PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        JucePlugin_Build_Standalone=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(OpenAmSpCompare PRIVATE OpenAMSPData juce::juce_audio_utils juce::juce_dsp
        $<$<PLATFORM_ID:Linux>:atomic>
        juce::juce_recommended_config_flags)
endif()
