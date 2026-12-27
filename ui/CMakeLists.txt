# SPDX-License-Identifier: AGPL-3.0-only
# The interface sources, compiled into the plug-in and into its tests.
file(GLOB CONTORT_UI_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp)
set(CONTORT_UI_SOURCES ${CONTORT_UI_FILES} PARENT_SCOPE)

# IBM Plex Sans 2.0.0, OFL-1.1 (THIRD_PARTY.md).
juce_add_binary_data(contort-fonts
  HEADER_NAME ContortFontData.h
  NAMESPACE fontdata
  SOURCES fonts/IBMPlexSans-Regular.ttf fonts/IBMPlexSans-SemiBold.ttf)
set_target_properties(contort-fonts PROPERTIES POSITION_INDEPENDENT_CODE ON)
