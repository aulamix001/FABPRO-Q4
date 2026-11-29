cmake_minimum_required(VERSION 3.22)

project(ProQ3Clone VERSION 1.1.2 LANGUAGES C CXX)

# The Windows download must load without a separate Visual C++ redistributable.
if(MSVC AND NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Caminho para o JUCE 8.0.4 (pode ser passado via -DJUCE_DIR="C:/JUCE" ou colocar a pasta JUCE ao lado/dentro do projeto)
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" JUCE_build EXCLUDE_FROM_ALL)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/JUCE" JUCE_build EXCLUDE_FROM_ALL)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../JUCE" JUCE_build EXCLUDE_FROM_ALL)
elseif(EXISTS "C:/JUCE/CMakeLists.txt")
    add_subdirectory("C:/JUCE" JUCE_build EXCLUDE_FROM_ALL)
else()
    find_package(JUCE CONFIG REQUIRED)
endif()

juce_add_plugin(ProQ3Clone
    COMPANY_NAME "SC Audio"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE ScAu
    PLUGIN_CODE Pq3C
    FORMATS VST3 Standalone
    PRODUCT_NAME "FABPRO-Q4"
)

target_sources(ProQ3Clone
    PRIVATE
        Source/PluginProcessor.h
        Source/PluginProcessor.cpp
        Source/PluginEditor.h
        Source/PluginEditor.cpp
        Source/FactoryPresets.h
        Source/SpectrumAnalyzerPanel.cpp
        Source/SpectrumMatchPanel.cpp
)

target_compile_definitions(ProQ3Clone
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        _USE_MATH_DEFINES=1
)

if(MSVC)
    target_compile_options(ProQ3Clone PRIVATE /W4 /MP /permissive- /Zc:__cplusplus /utf-8)
endif()

target_link_libraries(ProQ3Clone
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

include(CTest)
if(BUILD_TESTING)
    add_executable(fabpro_acceptance Tests/test_proq3_acceptance.cpp)
    # The original acceptance suite uses assert, including in Release.
    if(MSVC)
        target_compile_options(fabpro_acceptance PRIVATE /UNDEBUG)
    else()
        target_compile_options(fabpro_acceptance PRIVATE -UNDEBUG)
    endif()
    add_test(NAME dsp_model_acceptance COMMAND fabpro_acceptance)

    add_executable(fabpro_processor_tests Tests/test_processor.cpp)
    target_link_libraries(fabpro_processor_tests PRIVATE ProQ3Clone)
    target_include_directories(fabpro_processor_tests PRIVATE
        Source
        "$<TARGET_PROPERTY:ProQ3Clone,INCLUDE_DIRECTORIES>")
    add_test(NAME processor_integration COMMAND fabpro_processor_tests)
endif()
