# SPDX-License-Identifier: AGPL-3.0-only
# AU and the install-after-build step exist on macOS only.
set(CONTORT_FORMATS VST3)
if(APPLE)
  list(APPEND CONTORT_FORMATS AU)
endif()
option(CONTORT_INSTALL_PLUGINS "Copy the built plug-ins to the user's plug-in folders (macOS)" ${APPLE})

juce_add_plugin(Contort
  PRODUCT_NAME "Contort"
  COMPANY_NAME "Confine Project"
  BUNDLE_ID "org.confine.contort"
  PLUGIN_MANUFACTURER_CODE Cnfp
  PLUGIN_CODE Cntr
  FORMATS ${CONTORT_FORMATS}
  VST3_CATEGORIES Fx Distortion
  AU_MAIN_TYPE kAudioUnitType_Effect
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  COPY_PLUGIN_AFTER_BUILD ${CONTORT_INSTALL_PLUGINS}
  VST3_AUTO_MANIFEST FALSE)

# Everything but the plug-in entry point, shared with the tests (JUCE modules are built in each target).
file(GLOB CONTORT_PLUGIN_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
list(FILTER CONTORT_PLUGIN_FILES EXCLUDE REGEX "/PluginEntry[.]cpp$")
set(CONTORT_PLUGIN_CORE_SOURCES ${CONTORT_PLUGIN_FILES} PARENT_SCOPE)

target_sources(Contort PRIVATE PluginEntry.cpp ${CONTORT_PLUGIN_FILES} ${CONTORT_UI_SOURCES})
target_include_directories(Contort PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/ui)
target_compile_definitions(Contort PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0)
if(CONTORT_UI_SOURCES)
  target_compile_definitions(Contort PRIVATE CONTORT_HAS_EDITOR=1)
  target_link_libraries(Contort PRIVATE contort-fonts)
endif()

target_link_libraries(Contort
  PRIVATE
    contort-engine
    juce::juce_audio_utils
    juce::juce_dsp
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)

clap_juce_extensions_plugin(TARGET Contort
  CLAP_ID "org.confine.contort"
  CLAP_FEATURES audio-effect distortion stereo)

contort_enable_source_warnings(PluginEntry.cpp ${CONTORT_PLUGIN_FILES} ${CONTORT_UI_SOURCES})
# Warnings inside third-party headers are not ours to fix.
contort_third_party_headers(Contort)
if(CONTORT_INSTALL_PLUGINS)
  include(${CMAKE_SOURCE_DIR}/cmake/ContortSign.cmake)
  contort_adhoc_sign(Contort_All Contort_CLAP)
endif()
