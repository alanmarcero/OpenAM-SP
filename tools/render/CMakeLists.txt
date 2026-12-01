# The panel as a picture, headless (Linux):  cmake -S tools/render -B build-render -DK37_JUCE_DIR=/path/to/JUCE
cmake_minimum_required(VERSION 3.22)
project(K37Render VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(K37_JUCE_DIR "" CACHE PATH "a JUCE checkout (empty: from GitHub)")
if(K37_JUCE_DIR)
    add_subdirectory(${K37_JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.9 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()
set(R ${CMAKE_CURRENT_SOURCE_DIR}/../..)
juce_add_console_app(k37_render PRODUCT_NAME "k37_render")
juce_add_binary_data(K37RenderData SOURCES
    ${R}/fonts/FiraSans-SemiBold.ttf ${R}/fonts/FiraSans-Bold.ttf ${R}/fonts/AnonymousPro-Bold.ttf ${R}/res/swtdr34mz-tag.png)
target_sources(k37_render PRIVATE render.cpp
    ${R}/swtd-remote/SwtdRemote.cpp ${R}/src/PluginProcessor.cpp ${R}/src/PluginEditor.cpp ${R}/src/Art.cpp
    ${R}/dsp/konsequent.c ${R}/dsp/params.c ${R}/dsp/params_data.c ${R}/dsp/presets.c ${R}/dsp/fx.c)
target_include_directories(k37_render PRIVATE ${R}/dsp ${R}/src ${R}/swtd-remote)
target_compile_definitions(k37_render PRIVATE
    JucePlugin_Name="KONSEQUENT 73" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1 JucePlugin_ProducesMidiOutput=0
    JucePlugin_IsMidiEffect=0 JucePlugin_EditorRequiresKeyboardFocus=0
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=0 JUCE_JACK=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_REPORT_APP_USAGE=0
    JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XSHM=0 JUCE_USE_XRENDER=0 JUCE_USE_XCURSOR=0
    JUCE_MODAL_LOOPS_PERMITTED=0)
target_link_libraries(k37_render PRIVATE K37RenderData juce::juce_audio_utils juce::juce_recommended_config_flags)

# the window's size kept (tools/render/ui_test.cpp)
juce_add_console_app(k37_ui_test PRODUCT_NAME "k37_ui_test")
target_sources(k37_ui_test PRIVATE ui_test.cpp
    ${R}/swtd-remote/SwtdRemote.cpp ${R}/src/PluginProcessor.cpp ${R}/src/PluginEditor.cpp ${R}/src/Art.cpp
    ${R}/dsp/konsequent.c ${R}/dsp/params.c ${R}/dsp/params_data.c ${R}/dsp/presets.c ${R}/dsp/fx.c)
target_include_directories(k37_ui_test PRIVATE ${R}/dsp ${R}/src ${R}/swtd-remote)
get_target_property(K37_DEFS k37_render COMPILE_DEFINITIONS)
target_compile_definitions(k37_ui_test PRIVATE ${K37_DEFS})
target_link_libraries(k37_ui_test PRIVATE K37RenderData juce::juce_audio_utils juce::juce_recommended_config_flags)
