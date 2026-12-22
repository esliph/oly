set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(OLY_BUILD_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})
option(OLY_BUILD_BENCH "Build the benchmarks" OFF)
option(OLY_SANITIZE "ASan + UBSan" OFF)
option(OLY_SANITIZE_THREAD "TSan" OFF)
option(OLY_WERROR "Warnings become errors" ${PROJECT_IS_TOP_LEVEL})
option(OLY_VEC_REPORT "Vectorization report in the benchmarks" OFF)
option(OLY_BUILD_GAMES "Build the games (requires ./spur ts first)" OFF)
option(OLY_BUILD_NATIVE_HOST "Build the native host (fetches SDL3)" OFF)
option(OLY_USE_SYSTEM_SDL3 "Build against an installed SDL3 instead of the fetched one" OFF)
option(OLY_DISTRIBUTION "Configure a distribution: game targets leave their development plugins out and get a package" OFF)
option(OLY_INSTALL "Install rules of the engine package" OFF)
option(OLY_ALLOW_UNTESTED_TOOLCHAIN "An Emscripten that is not the tested one only warns" OFF)
set(OLY_ENABLE_ASSERTS "" CACHE STRING "0/1; empty = 0 with NDEBUG, otherwise 1")

set(OLY_SDL3_LICENSE_FILE "" CACHE FILEPATH "The license of the SDL3 of OLY_USE_SYSTEM_SDL3, when it was installed without one")

find_program(OLY_NODE node)
set(OLY_SCHEMA_TOOL ${PROJECT_SOURCE_DIR}/build/schema-tool/bin/oly-schema CACHE FILEPATH "oly-schema executable that WASM builds of oly_add_game run")

oly_environment(OLY_ENVIRONMENT)
# A cache entry reaches the directory of a game that fetched the engine; a normal variable stays in the engine's scope.
set(OLY_ENGINE_IS_TOP_LEVEL ${PROJECT_IS_TOP_LEVEL} CACHE INTERNAL "Whether the engine is the top-level project; a game reads it from its own scope")
set(OLY_ENVIRONMENT "${OLY_ENVIRONMENT}" CACHE INTERNAL "The environment this build targets")

if(OLY_BUILD_NATIVE_HOST AND EMSCRIPTEN)
  message(FATAL_ERROR "OLY_BUILD_NATIVE_HOST is for native builds, not for Emscripten")
endif()

if(OLY_INSTALL AND NOT OLY_BUILD_NATIVE_HOST)
  message(FATAL_ERROR "OLY_INSTALL requires OLY_BUILD_NATIVE_HOST: the package holds the native host and every plugin")
endif()

if(OLY_INSTALL AND NOT OLY_PACKAGE_PLATFORM MATCHES "^(linux-x64|windows-x64-msvcrt|windows-x64-ucrt)$")
  message(FATAL_ERROR "OLY_INSTALL requires OLY_PACKAGE_PLATFORM: linux-x64, windows-x64-msvcrt or windows-x64-ucrt")
endif()

if(OLY_INSTALL AND OLY_USE_SYSTEM_SDL3)
  message(FATAL_ERROR "the engine package bundles its own SDL3: turn OLY_USE_SYSTEM_SDL3 or OLY_INSTALL off")
endif()

if(OLY_BUILD_GAMES AND OLY_ENVIRONMENT STREQUAL "native" AND NOT OLY_BUILD_NATIVE_HOST)
  message(FATAL_ERROR "OLY_BUILD_GAMES on a native build requires OLY_BUILD_NATIVE_HOST")
endif()

if(EMSCRIPTEN)
  # ALLOW_MEMORY_GROWTH: the benchmarks create 1M entities. EXIT_RUNTIME=1: without it ctest does not see the exit
  # code of the program running in node.
  add_link_options(-sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1)
endif()

if(OLY_ENABLE_ASSERTS STREQUAL "")
  if(CMAKE_BUILD_TYPE MATCHES "^(Release|RelWithDebInfo|MinSizeRel)$")
    set(OLY_ASSERTS_ENABLED 0)
  else()
    set(OLY_ASSERTS_ENABLED 1)
  endif()
else()
  set(OLY_ASSERTS_ENABLED ${OLY_ENABLE_ASSERTS})
endif()

if(OLY_SANITIZE AND PROJECT_IS_TOP_LEVEL)
  # Global: the dependencies are instrumented too, avoiding mixed runtimes. Ignored in a subproject: the same flags would
  # instrument the whole build of the game that fetched the engine.
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

if(OLY_SANITIZE AND OLY_SANITIZE_THREAD)
  message(FATAL_ERROR "OLY_SANITIZE and OLY_SANITIZE_THREAD exclude each other")
endif()

if(OLY_SANITIZE_THREAD AND PROJECT_IS_TOP_LEVEL)
  add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
  add_link_options(-fsanitize=thread)
endif()
