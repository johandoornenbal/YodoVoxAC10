cmake_minimum_required(VERSION 3.22)
project(YodoVoxAC10 VERSION 0.12.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)
option(YODO_BUILD_PLUGIN "Build the JUCE plug-in" ON)
set(JUCE_PATH "" CACHE PATH "Optional existing JUCE 8.0.12 checkout")

add_library(yodo_amp INTERFACE)
target_include_directories(yodo_amp INTERFACE Source)
add_executable(amp_render tools/AmpRender.cpp)
target_link_libraries(amp_render PRIVATE yodo_amp)

if(BUILD_TESTING)
  add_executable(amp_checks tests/AmpChecks.cpp)
  target_link_libraries(amp_checks PRIVATE yodo_amp)
  add_test(NAME amp_dsp COMMAND amp_checks)
endif()

if(YODO_BUILD_PLUGIN)
  include(FetchContent)
  if(JUCE_PATH)
    add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE")
  else()
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
      GIT_TAG 29396c22c93392d6738e021b83196283d6e4d850 GIT_SHALLOW FALSE)
    FetchContent_MakeAvailable(JUCE)
  endif()
  set(formats VST3)
  if(APPLE)
    list(APPEND formats AU)
  endif()
  juce_add_plugin(YodoVoxAC10
    COMPANY_NAME "Doornenbal Audio"
    BUNDLE_ID "nl.doornenbal.yodovoxac10"
    PLUGIN_MANUFACTURER_CODE Jdau
    PLUGIN_CODE Yvac
    FORMATS ${formats}
    PRODUCT_NAME "YodoVoxAC10"
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE VST3_CATEGORIES Fx Distortion)
  juce_generate_juce_header(YodoVoxAC10)
  target_sources(YodoVoxAC10 PRIVATE Source/Plugin.cpp)
  target_compile_definitions(YodoVoxAC10 PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
  target_link_libraries(YodoVoxAC10 PRIVATE yodo_amp juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
  if(BUILD_TESTING)
    add_executable(plugin_checks tests/PluginChecks.cpp)
    target_include_directories(plugin_checks PRIVATE "${JUCE_MODULES_DIR}")
    target_compile_definitions(plugin_checks PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1)
    target_link_libraries(plugin_checks PRIVATE YodoVoxAC10)
    add_test(NAME plugin_wrapper COMMAND plugin_checks)
  endif()
endif()

