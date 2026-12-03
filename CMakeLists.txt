cmake_minimum_required(VERSION 3.24)

project(PitchShifter VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# Universal binary on macOS (Intel + Apple Silicon)
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

if(MSVC)
    add_compile_definitions(_USE_MATH_DEFINES)
endif()

option(PITCHSHIFTER_BUILD_TESTS "Build the offline DSP tests" ON)

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.17-security
    GIT_SHALLOW    ON
)
FetchContent_MakeAvailable(JUCE)

# Signalsmith Stretch (MIT) - high quality spectral pitch shifting. Vendored in ThirdParty/
# with a small accuracy patch; it needs Signalsmith Linear (MIT) for its FFTs.
FetchContent_Declare(
    signalsmith-linear
    GIT_REPOSITORY https://github.com/Signalsmith-Audio/linear.git
    GIT_TAG        0.6.4
    GIT_SHALLOW    ON
    SYSTEM
)
FetchContent_MakeAvailable(signalsmith-linear)

add_library(signalsmith-stretch INTERFACE)
target_include_directories(signalsmith-stretch SYSTEM INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty)
target_link_libraries(signalsmith-stretch INTERFACE signalsmith-linear)

# Formats: VST3 everywhere, AU on macOS, LV2 on Linux, plus a standalone app.
set(PS_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PS_FORMATS AU)
endif()
if(UNIX AND NOT APPLE)
    list(APPEND PS_FORMATS LV2)
endif()

juce_add_plugin(PitchShifter
    COMPANY_NAME                "PitchShifter"
    BUNDLE_ID                   "com.pitchshifter.pitchshifter"
    PRODUCT_NAME                "Pitch Shifter"
    PLUGIN_MANUFACTURER_CODE    Ptsh
    PLUGIN_CODE                 Psh1
    FORMATS                     ${PS_FORMATS}
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Pitch Shift
    AU_MAIN_TYPE                kAudioUnitType_Effect
    LV2URI                      "https://github.com/slideintomypictochat/Pitch-Shifter"
)

target_sources(PitchShifter PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/UI/XmbIcons.cpp
    Source/UI/XmbMenu.cpp
)

target_include_directories(PitchShifter PRIVATE Source)

target_compile_definitions(PitchShifter PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(PitchShifter
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        signalsmith-stretch
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# The spectral engine is heavy on maths: keep it optimised even in Debug builds.
if(MSVC)
    target_compile_options(PitchShifter PRIVATE $<$<CONFIG:Debug>:/O2>)
else()
    target_compile_options(PitchShifter PRIVATE $<$<CONFIG:Debug>:-O2>)
endif()

if(PITCHSHIFTER_BUILD_TESTS)
    add_executable(PitchShifterTests Tests/DspTests.cpp)
    target_include_directories(PitchShifterTests PRIVATE Source)
    target_link_libraries(PitchShifterTests PRIVATE signalsmith-stretch)
    enable_testing()
    add_test(NAME dsp COMMAND PitchShifterTests)
endif()
