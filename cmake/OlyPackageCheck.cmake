# Whether the prebuilt package fits the compiler that loads it. This file only defines functions, so
# cmake/tests/package_check.cmake can include it in script mode.

# oly_probe_compiler(<prefix>): <prefix>_MACROS is what the C++ compiler of this configure predefines, with the macros of its
# standard library and C library; empty when the compiler does not take GCC's flags.
function(oly_probe_compiler prefix)
  set(source ${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/oly_probe_compiler.cpp)

  file(WRITE ${source} "#include <cstdlib>\n")

  separate_arguments(flags NATIVE_COMMAND "${CMAKE_CXX_FLAGS}")
  execute_process(
    COMMAND ${CMAKE_CXX_COMPILER} ${flags} -dM -E ${source}
    OUTPUT_VARIABLE macros
    RESULT_VARIABLE result
    ERROR_QUIET)

  if(NOT result EQUAL 0)
    set(macros "")
  endif()

  set(${prefix}_MACROS "${macros}" PARENT_SCOPE)
endfunction()

# oly_macro(<outputVariable> <macros> <name>): the value of a macro in the text of -dM -E. <outputVariable> is unset when the
# text does not define it, and may be empty when it does.
function(oly_macro outputVariable macros name)
  if("\n${macros}" MATCHES "\n#define ${name}( ([^\r\n]*))?[\r\n]")
    set(${outputVariable} "${CMAKE_MATCH_2}" PARENT_SCOPE)
  else()
    unset(${outputVariable} PARENT_SCOPE)
  endif()
endfunction()

# oly_package_refusal(<outputVariable> PLATFORM <platform> GLIBCXX_RELEASE <n> GLIBC_MINIMUM <v> MACROS <text>
#                     [ENABLE_ASSERTS <value>] [SYSTEM_SDL3])
# Empty when a package built for <platform> with that libstdc++ fits the compiler the macros describe, else the reason.
function(oly_package_refusal outputVariable)
  cmake_parse_arguments(PARSE_ARGV 1 PACKAGE "SYSTEM_SDL3" "PLATFORM;GLIBCXX_RELEASE;GLIBC_MINIMUM;MACROS;ENABLE_ASSERTS" "")

  foreach(name __EMSCRIPTEN__ _MSC_VER __GLIBCXX__ _GLIBCXX_RELEASE __x86_64__ __linux__ _WIN32 _UCRT __GLIBC__ __GLIBC_MINOR__)
    oly_macro(${name} "${PACKAGE_MACROS}" ${name})
  endforeach()

  if(DEFINED __GLIBC__)
    set(glibc ${__GLIBC__}.${__GLIBC_MINOR__})
  else()
    set(glibc "another C library")
  endif()

  if(DEFINED _WIN32 AND DEFINED _UCRT)
    set(target windows-x64-ucrt)
  elseif(DEFINED _WIN32)
    set(target windows-x64-msvcrt)
  elseif(DEFINED __linux__)
    set(target linux-x64)
  else()
    set(target none)
  endif()

  string(REGEX MATCH "^[a-z]+" packageSystem ${PACKAGE_PLATFORM})
  string(REGEX MATCH "^[a-z]+" targetSystem ${target})
  string(REGEX MATCH "[a-z]+$" packageRuntime ${PACKAGE_PLATFORM})
  set(refusal "")

  if(DEFINED __EMSCRIPTEN__)
    set(refusal "a web game builds the engine from source")
  elseif(DEFINED _MSC_VER OR NOT DEFINED __GLIBCXX__)
    set(refusal "it needs GCC's standard library (libstdc++)")
  elseif(NOT DEFINED __x86_64__ OR NOT targetSystem STREQUAL packageSystem)
    set(refusal "it is built for ${PACKAGE_PLATFORM}")
  elseif(NOT target STREQUAL PACKAGE_PLATFORM)
    set(refusal "it uses the C runtime ${packageRuntime}, and this compiler the other one")
  elseif(_GLIBCXX_RELEASE LESS PACKAGE_GLIBCXX_RELEASE)
    set(refusal "it needs GCC ${PACKAGE_GLIBCXX_RELEASE} or newer")
  elseif(DEFINED __linux__ AND (NOT DEFINED __GLIBC__ OR glibc VERSION_LESS PACKAGE_GLIBC_MINIMUM))
    set(refusal "it needs glibc ${PACKAGE_GLIBC_MINIMUM} or newer, and this system has ${glibc}")
  elseif(NOT "${PACKAGE_ENABLE_ASSERTS}" STREQUAL "")
    set(refusal "OLY_ENABLE_ASSERTS=${PACKAGE_ENABLE_ASSERTS} needs the engine compiled with it")
  elseif(PACKAGE_SYSTEM_SDL3)
    set(refusal "OLY_USE_SYSTEM_SDL3 needs the engine compiled against that SDL3")
  endif()

  set(${outputVariable} "${refusal}" PARENT_SCOPE)
endfunction()
