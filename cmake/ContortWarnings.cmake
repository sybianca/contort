# SPDX-License-Identifier: AGPL-3.0-only
# Zero compiler warnings in engine/, plugin/ and ui/: every warning is an error.
function(contort_enable_warnings target)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
  elseif(MSVC)
    target_compile_options(${target} PRIVATE /W4 /WX)
  endif()
endfunction()

# Same rule, limited to the given files. For targets that also compile third-party sources (JUCE
# modules are built inside the plug-in target), which must not inherit our warning flags.
function(contort_enable_source_warnings)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    set(flags -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Werror)
  elseif(MSVC)
    set(flags /W4 /WX)
  endif()
  set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "${flags}")
endfunction()

function(contort_third_party_headers target)
  target_include_directories(${target} SYSTEM PRIVATE
    ${CMAKE_SOURCE_DIR}/libs/JUCE/modules
    ${CMAKE_SOURCE_DIR}/libs/clap-juce-extensions/include
    ${CMAKE_SOURCE_DIR}/libs/clap-juce-extensions/clap-libs/clap/include
    ${CMAKE_SOURCE_DIR}/libs/clap-juce-extensions/clap-libs/clap-helpers/include)
endfunction()
