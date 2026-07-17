cmake_minimum_required(VERSION 3.22)

project(MidiCap VERSION 1.0.4 LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout")

if(NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE was not found at ${JUCE_DIR}. Set JUCE_DIR to a JUCE checkout.")
endif()

add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")

juce_add_plugin(MidiCap
    COMPANY_NAME "Santismo"
    COMPANY_WEBSITE "https://santismo.com"
    BUNDLE_ID "com.santismo.midicap"
    PLUGIN_MANUFACTURER_CODE StTr
    PLUGIN_CODE MdCp
    FORMATS AU
    PRODUCT_NAME "MidiCap"
    DESCRIPTION "Transport-aware MIDI capture for Logic Pro"
    VERSION "1.0.4"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_MIDIProcessor
    AU_SANDBOX_SAFE TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(MidiCap PRIVATE
    Source/CaptureEngine.cpp
    Source/CaptureEngine.h
    Source/MidiExport.cpp
    Source/MidiExport.h
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h)

target_compile_definitions(MidiCap PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=1)

target_link_libraries(MidiCap PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_generate_juce_header(MidiCap)

if(APPLE)
    set(USER_COMPONENT_DIR "$ENV{HOME}/Library/Audio/Plug-Ins/Components")
    add_custom_command(TARGET MidiCap_AU POST_BUILD
        COMMAND /usr/bin/codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:MidiCap_AU>"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${USER_COMPONENT_DIR}"
        COMMAND "${CMAKE_COMMAND}" -E remove_directory "${USER_COMPONENT_DIR}/MidiCap.component"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "$<TARGET_BUNDLE_DIR:MidiCap_AU>"
                "${USER_COMPONENT_DIR}/MidiCap.component"
        COMMENT "Ad-hoc signing and installing MidiCap.component")
endif()

option(MIDICAP_BUILD_TESTS "Build MidiCap timing/export tests" ON)
if(MIDICAP_BUILD_TESTS)
    enable_testing()
    add_executable(MidiCapTests
        Tests/CaptureEngineTests.cpp
        Source/CaptureEngine.cpp
        Source/MidiExport.cpp)
    target_include_directories(MidiCapTests PRIVATE Source)
    target_compile_definitions(MidiCapTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(MidiCapTests PRIVATE
        juce::juce_audio_basics
        juce::juce_core
        juce::juce_events
        juce::juce_recommended_config_flags)
    add_test(NAME MidiCapTests COMMAND MidiCapTests)
endif()
