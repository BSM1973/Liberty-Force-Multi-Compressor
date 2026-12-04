cmake_minimum_required(VERSION 3.22)
project(ForceMultiCompressor VERSION 0.1.6 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  add_compile_options(/utf-8 /W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

set(force_plugin_formats VST3 Standalone)
if(APPLE)
  list(APPEND force_plugin_formats AU)
endif()

juce_add_plugin(ForceMultiCompressor
  COMPANY_NAME "Liberty Music Software"
  BUNDLE_ID com.libertymusicsoftware.forcemulticompressor
  PLUGIN_MANUFACTURER_CODE Lbms
  PLUGIN_CODE FmCp
  FORMATS ${force_plugin_formats}
  PRODUCT_NAME "Force Multi Compressor"
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(ForceMultiCompressor PRIVATE
  src/PluginProcessor.cpp
  src/PluginEditor.cpp)
target_include_directories(ForceMultiCompressor PRIVATE src)
target_compile_definitions(ForceMultiCompressor PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(ForceMultiCompressor PRIVATE
  juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

enable_testing()
add_executable(force_dsp_tests tests/dsp.cpp src/Dynamics.h)
target_include_directories(force_dsp_tests PRIVATE src)
target_link_libraries(force_dsp_tests PRIVATE juce::juce_core)
add_test(NAME force_dsp_tests COMMAND force_dsp_tests)

add_executable(force_plugin_integration_tests tests/plugin_integration.cpp)
target_include_directories(force_plugin_integration_tests PRIVATE src)
target_link_libraries(force_plugin_integration_tests PRIVATE
  ForceMultiCompressor
  juce::juce_audio_utils
  juce::juce_recommended_config_flags)
add_test(NAME force_plugin_integration_tests COMMAND force_plugin_integration_tests)
