cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Build macOS Universal Binary (Apple Silicon + Intel)" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS deployment version" FORCE)
endif()

project(QiviFrequency VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_subdirectory(JUCE)

juce_add_binary_data(QiviFrequencyBinaryData
    SOURCES
        Resources/Fonts/Montserrat-Medium.ttf
        Resources/Fonts/Montserrat-Bold.ttf
        Resources/Images/logo.png
)

if(APPLE)
    set(QIVI_PLUGIN_FORMATS VST3 AU Standalone)
else()
    set(QIVI_PLUGIN_FORMATS VST3 Standalone)
endif()

juce_add_plugin(QiviFrequency
    COMPANY_NAME "QIVI Audio"
    BUNDLE_ID "com.QiviAudio.Frequency"
    PLUGIN_MANUFACTURER_CODE Qivi
    PLUGIN_CODE QvFq
    FORMATS ${QIVI_PLUGIN_FORMATS}
    PRODUCT_NAME "QIVI Frequency"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
)

target_sources(QiviFrequency PRIVATE
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/CustomLookAndFeel.h
    Source/BandControlPanel.h
    Source/EQBand.h
    Source/Fifo.h
    Source/SpectrumAnalyzer.h
    Source/SpectrumAnalyzer.cpp
    Source/EQCurveComponent.h
    Source/EQCurveComponent.cpp
)

target_compile_definitions(QiviFrequency PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(QiviFrequency PRIVATE
    QiviFrequencyBinaryData
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

add_executable(QiviFrequencyTests
    Tests/AutomatedTestSuite.cpp
)

target_link_libraries(QiviFrequencyTests PRIVATE
    QiviFrequency
    QiviFrequencyBinaryData
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

if(WIN32)
    target_link_libraries(QiviFrequencyTests PRIVATE psapi)
endif()

if(MSVC)
    target_link_options(QiviFrequencyTests PRIVATE "/STACK:8388608")
endif()

if(TARGET QiviFrequency_VST3)
    add_custom_command(TARGET QiviFrequency_VST3 POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/Export"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${CMAKE_CURRENT_SOURCE_DIR}/Export/QIVI Frequency.vst3"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/QiviFrequency_artefacts/$<CONFIG>/VST3/QIVI Frequency.vst3"
            "${CMAKE_CURRENT_SOURCE_DIR}/Export/QIVI Frequency.vst3"
        COMMENT "Updating QIVI Frequency.vst3 in Export folder..."
    )
endif()

if(APPLE AND TARGET QiviFrequency_AU)
    add_custom_command(TARGET QiviFrequency_AU POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_SOURCE_DIR}/Export"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${CMAKE_CURRENT_SOURCE_DIR}/Export/QIVI Frequency.component"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/QiviFrequency_artefacts/$<CONFIG>/AU/QIVI Frequency.component"
            "${CMAKE_CURRENT_SOURCE_DIR}/Export/QIVI Frequency.component"
        COMMENT "Updating QIVI Frequency.component in Export folder..."
    )
endif()
