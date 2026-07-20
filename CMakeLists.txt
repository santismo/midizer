cmake_minimum_required(VERSION 3.22)

project(Midizer VERSION 2.0.0 LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
set(JUCE_DIR "" CACHE PATH "Path to a JUCE source checkout")

if(NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE was not found at ${JUCE_DIR}. Set JUCE_DIR to a JUCE checkout.")
endif()

add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")

juce_add_plugin(Midizer
    COMPANY_NAME "Santismo"
    COMPANY_WEBSITE "https://santismo.com"
    BUNDLE_ID "com.santismo.midizer"
    PLUGIN_MANUFACTURER_CODE StTr
    PLUGIN_CODE MdZr
    FORMATS AU
    PRODUCT_NAME "Midizer"
    DESCRIPTION "Transport-aware MIDI capture for Logic Pro"
    VERSION "2.0.0"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_MIDIProcessor
    AU_SANDBOX_SAFE TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Midizer PRIVATE
    Source/CaptureEngine.cpp
    Source/CaptureEngine.h
    Source/MidiExport.cpp
    Source/MidiExport.h
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h)

target_compile_definitions(Midizer PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_MODAL_LOOPS_PERMITTED=1)

target_link_libraries(Midizer PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

juce_generate_juce_header(Midizer)

juce_add_console_app(MidizerEditorScreenshot PRODUCT_NAME "Midizer Editor Screenshot")
juce_generate_juce_header(MidizerEditorScreenshot)
target_sources(MidizerEditorScreenshot PRIVATE Tests/EditorScreenshot.cpp)
target_include_directories(MidizerEditorScreenshot PRIVATE Source)
target_compile_features(MidizerEditorScreenshot PRIVATE cxx_std_20)
target_compile_definitions(MidizerEditorScreenshot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(MidizerEditorScreenshot PRIVATE Midizer juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

if(APPLE)
    set(USER_COMPONENT_DIR "$ENV{HOME}/Library/Audio/Plug-Ins/Components")
    add_custom_command(TARGET Midizer_AU POST_BUILD
        COMMAND /usr/bin/codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:Midizer_AU>"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${USER_COMPONENT_DIR}"
        COMMAND "${CMAKE_COMMAND}" -E remove_directory "${USER_COMPONENT_DIR}/Midizer.component"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "$<TARGET_BUNDLE_DIR:Midizer_AU>"
                "${USER_COMPONENT_DIR}/Midizer.component"
        COMMENT "Ad-hoc signing and installing Midizer.component")
endif()

option(MIDIZER_BUILD_TESTS "Build Midizer timing/export tests" ON)
if(MIDIZER_BUILD_TESTS)
    enable_testing()
    add_executable(MidizerTests
        Tests/CaptureEngineTests.cpp
        Source/CaptureEngine.cpp
        Source/MidiExport.cpp)
    target_include_directories(MidizerTests PRIVATE Source)
    target_compile_definitions(MidizerTests PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)
    target_link_libraries(MidizerTests PRIVATE
        juce::juce_audio_basics
        juce::juce_core
        juce::juce_events
        juce::juce_recommended_config_flags)
    add_test(NAME MidizerTests COMMAND MidizerTests)
endif()
