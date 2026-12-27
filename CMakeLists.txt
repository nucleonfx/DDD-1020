cmake_minimum_required(VERSION 3.22)
project(DDD1020 VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static MSVC runtime: the plugin runs without the VC++ redistributable installed
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE is downloaded in exactly this version, unless JUCE_DIR points to a copy you already have
set(JUCE_GIT_TAG "8.0.18-security" CACHE STRING "JUCE version to download when JUCE_DIR is not set")
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" juce)
else()
    include(FetchContent)
    FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                              GIT_TAG ${JUCE_GIT_TAG} GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(juce)
endif()

set(PLUGIN_FORMATS VST3)
if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
endif()

# The two four-letter codes and the bundle ID identify the plugin in saved projects: never change them
juce_add_plugin(DDD1020
    COMPANY_NAME "Nucleon FX"
    BUNDLE_ID com.NucleonFX.DDD1020
    PLUGIN_MANUFACTURER_CODE Unof
    PLUGIN_CODE Sd12
    PRODUCT_NAME "DDD-1020 Dual Delay"
    FORMATS ${PLUGIN_FORMATS}
    VST3_CATEGORIES Fx Delay
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

# The two built-in skins: their settings (looks.json) and pictures
file(GLOB SKIN_FILES CONFIGURE_DEPENDS Assets/looks.json Assets/vintage_*.* Assets/modern_*.*)
juce_add_binary_data(DDD1020Assets SOURCES ${SKIN_FILES})

target_sources(DDD1020 PRIVATE
    Source/PluginProcessor.cpp Source/PluginProcessor.h Source/PluginEditor.h Source/Skin.h
    Source/DelayEngine.h Source/DialMapping.h Source/Presets.h)
target_compile_definitions(DDD1020 PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(DDD1020
    PRIVATE DDD1020Assets juce::juce_audio_processors
    PUBLIC  juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Tests of the audio engine:  cmake --build build --target engine_test compare_engine
add_executable(engine_test EXCLUDE_FROM_ALL test/engine_test.cpp)
add_executable(compare_engine EXCLUDE_FROM_ALL test/compare_engine.cpp)
