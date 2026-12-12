cmake_minimum_required(VERSION 3.22)
set(APP_NAME "Cadenza" CACHE STRING "Product name")
project(Cadenza VERSION 1.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "" FORCE)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_subdirectory(tracktion_engine/modules/juce)
add_subdirectory(tracktion_engine/modules)

# shine: small LGPL MP3 encoder used for "Export as MP3"
file(GLOB SHINE_SOURCES third_party/shine/src/*.c)
add_library(shine STATIC ${SHINE_SOURCES})
target_include_directories(shine PUBLIC third_party/shine/src)
set_target_properties(shine PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  target_compile_options(shine PRIVATE /W0)
else()
  target_compile_options(shine PRIVATE -w)
endif()

juce_add_gui_app(Cadenza
  PRODUCT_NAME "${APP_NAME}"
  COMPANY_NAME "SantaNarko"
  BUNDLE_ID "com.santanarko.cadenza"
  MICROPHONE_PERMISSION_ENABLED TRUE
  MICROPHONE_PERMISSION_TEXT "Cadenza records your microphone or instrument into your songs"
  NEEDS_CURL FALSE
  NEEDS_WEB_BROWSER FALSE
  PLUGINHOST_AU TRUE
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icon.png"
  DOCUMENT_EXTENSIONS cadenza
  HARDENED_RUNTIME_ENABLED FALSE
  VERSION ${PROJECT_VERSION})
juce_generate_juce_header(Cadenza)

# Instrument samples (CC0, VSCO-2 CE) built into the app and unpacked on first use
file(GLOB CADENZA_SOUNDS CONFIGURE_DEPENDS Resources/Sounds/*.ogg)
juce_add_binary_data(CadenzaSounds HEADER_NAME CadenzaSounds.h NAMESPACE CadenzaSounds SOURCES ${CADENZA_SOUNDS} Resources/Lang/lt.txt)
set_target_properties(CadenzaSounds PROPERTIES POSITION_INDEPENDENT_CODE ON)

file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS Source/*.cpp Source/*.h)
target_sources(Cadenza PRIVATE ${APP_SOURCES})

target_compile_definitions(Cadenza PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_PLUGINHOST_VST3=1
  JUCE_PLUGINHOST_AU=1
  JUCE_PLUGINHOST_LADSPA=0
  JUCE_MODAL_LOOPS_PERMITTED=1
  JUCE_STRICT_REFCOUNTEDPOINTER=1
  TRACKTION_ENABLE_TIMESTRETCH_SOUNDTOUCH=1
  JUCE_USE_FLAC=1
  JUCE_USE_OGGVORBIS=1
  APP_NAME="${APP_NAME}"
  APP_VERSION="${PROJECT_VERSION}")

if(UNIX AND NOT APPLE)
  target_link_libraries(Cadenza PRIVATE "-latomic")
endif()
if(APPLE)
  target_compile_options(Cadenza PRIVATE "-fno-aligned-allocation")
endif()

target_link_libraries(Cadenza PRIVATE
  shine
  CadenzaSounds
  tracktion::tracktion_engine
  tracktion::tracktion_graph
  tracktion::tracktion_core
  juce::juce_audio_utils
  juce::juce_dsp
  juce::juce_recommended_config_flags
  juce::juce_recommended_warning_flags)
