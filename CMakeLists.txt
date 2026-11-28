cmake_minimum_required(VERSION 3.22)
project(DiamondKingCobraTune VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE is downloaded automatically, or use a local copy with -DJUCE_DIR_LOCAL=/path/to/JUCE
if(JUCE_DIR_LOCAL)
  add_subdirectory(${JUCE_DIR_LOCAL} JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.6 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

set(DKC_FORMATS VST3)
if(APPLE)
  list(APPEND DKC_FORMATS AU Standalone)
elseif(WIN32)
  list(APPEND DKC_FORMATS Standalone)
endif()

juce_add_plugin(CobraTune
  PRODUCT_NAME "Diamond King Corba Auto Tune"        # ':' is not allowed in file names
  COMPANY_NAME "Diamond King Corba"
  BUNDLE_ID com.diamondkingcorba.autotune
  PLUGIN_MANUFACTURER_CODE Dkcb
  PLUGIN_CODE Ctun
  FORMATS ${DKC_FORMATS}
  VST3_CATEGORIES Fx "Pitch Shift"
  AU_MAIN_TYPE kAudioUnitType_Effect
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  MICROPHONE_PERMISSION_ENABLED TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(CobraTune PRIVATE
  Source/Tuner.cpp
  Source/PluginProcessor.cpp
  Source/PluginEditor.cpp)

target_compile_definitions(CobraTune PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)

# Linux only ships the VST3, so it skips juce_audio_utils (which needs ALSA)
if(UNIX AND NOT APPLE)
  set(DKC_MODULE juce::juce_audio_processors)
else()
  set(DKC_MODULE juce::juce_audio_utils)
endif()

target_link_libraries(CobraTune
  PRIVATE ${DKC_MODULE}
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(DKC_BUILD_TESTS "Build the detection test" OFF)
if(DKC_BUILD_TESTS)
  add_executable(TunerTest Source/Tuner.cpp Tests/test_tuner.cpp)
  add_executable(PluginTest Tests/test_plugin.cpp)
  target_link_libraries(PluginTest PRIVATE CobraTune)
  target_include_directories(PluginTest PRIVATE $<TARGET_PROPERTY:CobraTune,INCLUDE_DIRECTORIES>)
  target_compile_definitions(PluginTest PRIVATE $<TARGET_PROPERTY:CobraTune,COMPILE_DEFINITIONS>)
endif()
