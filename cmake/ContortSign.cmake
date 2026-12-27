# SPDX-License-Identifier: AGPL-3.0-only
# Local ad hoc signature of the installed bundles (macOS only). Runs after every format is built and
# installed, because the CLAP bundle is copied by its own target.
function(contort_adhoc_sign)
  if(NOT APPLE)
    return()
  endif()
  add_custom_target(contort_sign ALL
    COMMAND ${CMAKE_COMMAND}
            "-DBUNDLE_DIRS=$ENV{HOME}/Library/Audio/Plug-Ins/VST3/Contort.vst3\|$ENV{HOME}/Library/Audio/Plug-Ins/Components/Contort.component\|$ENV{HOME}/Library/Audio/Plug-Ins/CLAP/Contort.clap"
            -P ${CMAKE_SOURCE_DIR}/cmake/SignBundles.cmake
    VERBATIM)
  add_dependencies(contort_sign ${ARGN})
endfunction()
