cmake_minimum_required(VERSION 3.22)
# Has to come before project(), or CMake builds for the version of macOS it is running on.
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
project(HypertranceSynth VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Use a local JUCE with -DJUCE_PATH=/path/to/JUCE, or let CMake download it.
set(JUCE_PATH "" CACHE PATH "Path to a JUCE 8 checkout")
option(HT_BUILD_TESTS "Build the console test runner" ON)
if(JUCE_PATH)
    add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.14 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    enable_language(OBJCXX)
    set(HT_FORMATS VST3 AU Standalone)
else()
    set(HT_FORMATS VST3 Standalone)
endif()

juce_add_plugin(HypertranceSynth
    PRODUCT_NAME "Hypertrance Synth"
    COMPANY_NAME "HypertranceSynth"
    BUNDLE_ID "com.hypertrancesynth.synth"
    PLUGIN_MANUFACTURER_CODE Hypr
    PLUGIN_CODE Ht99
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE        # without it, macOS never delivers typing to the preset name and search boxes
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    FORMATS ${HT_FORMATS})

file(GLOB HT_SOURCES CONFIGURE_DEPENDS Source/*.cpp Source/*.h Source/dsp/*.cpp Source/dsp/*.h Source/ui/*.cpp Source/ui/*.h)
target_sources(HypertranceSynth PRIVATE ${HT_SOURCES})
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${HT_SOURCES})

juce_add_binary_data(HypertranceAssets SOURCES
    Assets/HyperPixel-Regular.ttf Assets/HyperPixel-Bold.ttf Assets/Orbitron-Bold.ttf
    Assets/hero.jpg Assets/hub.jpg Assets/logo.png Assets/knob.png Assets/bigknob.png Assets/blades.png Assets/jack.png)

target_compile_definitions(HypertranceSynth PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(HypertranceSynth
    PRIVATE HypertranceAssets
    PUBLIC juce::juce_audio_utils juce::juce_dsp
           juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(HT_BUILD_TESTS)
    # Compiles the plugin sources again as a console app, so tests run without a host.
    juce_add_console_app(HypertranceTests PRODUCT_NAME "HypertranceTests")
    target_sources(HypertranceTests PRIVATE Tests/Tests.cpp ${HT_SOURCES})
    target_compile_definitions(HypertranceTests PRIVATE
        JucePlugin_Name="Hypertrance Synth" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
    target_link_libraries(HypertranceTests
        PRIVATE HypertranceAssets juce::juce_audio_utils juce::juce_dsp
                juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    enable_testing()
    add_test(NAME HypertranceTests COMMAND HypertranceTests)
endif()
