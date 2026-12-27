# SPDX-License-Identifier: AGPL-3.0-only
file(GLOB test_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
add_executable(contort-plugin-tests ${test_sources} ${CONTORT_PLUGIN_CORE_SOURCES} ${CONTORT_UI_SOURCES})
target_include_directories(contort-plugin-tests PRIVATE ${CMAKE_SOURCE_DIR}/plugin ${CMAKE_SOURCE_DIR}/ui)
target_compile_definitions(contort-plugin-tests PRIVATE
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries(contort-plugin-tests PRIVATE
  contort-engine juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags clap_juce_extensions catch2)
if(CONTORT_UI_SOURCES)
  target_compile_definitions(contort-plugin-tests PRIVATE CONTORT_HAS_EDITOR=1)
  target_link_libraries(contort-plugin-tests PRIVATE contort-fonts)
endif()
contort_enable_source_warnings(${test_sources} ${CONTORT_PLUGIN_CORE_SOURCES} ${CONTORT_UI_SOURCES})
contort_third_party_headers(contort-plugin-tests)
# macOS: also watch malloc and the system locks, from whichever library calls them.
if(APPLE)
  add_library(contort-rt-interpose SHARED rt_interpose.c)
  target_link_libraries(contort-plugin-tests PRIVATE contort-rt-interpose)
  target_compile_definitions(contort-plugin-tests PRIVATE CONTORT_RT_INTERPOSE=1)
endif()
add_test(NAME plugin COMMAND contort-plugin-tests)
