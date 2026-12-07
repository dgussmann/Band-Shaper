cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "macOS architectures to build")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(BandShaper VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(BS_BUILD_TESTS "Build the command-line self-test" OFF)
option(BS_STANDALONE "Also build a standalone app (local testing)" OFF)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.15 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(BS_FORMATS VST3 AU)
if(BS_STANDALONE)
    list(APPEND BS_FORMATS Standalone)
endif()

juce_add_plugin(BandShaper
    PRODUCT_NAME "Band Shaper"
    COMPANY_NAME "dgussmann"
    BUNDLE_ID com.dgussmann.bandshaper
    PLUGIN_MANUFACTURER_CODE Dgsm
    PLUGIN_CODE Bsh1
    FORMATS ${BS_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(BandShaper PRIVATE Source/BandEngine.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(BandShaper PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(BandShaper
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(BS_BUILD_TESTS)
    add_executable(BandShaperTests Tests/SelfTest.cpp Source/BandEngine.cpp)
    target_include_directories(BandShaperTests PRIVATE Source)
endif()
