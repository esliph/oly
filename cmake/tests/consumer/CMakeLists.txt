cmake_minimum_required(VERSION 3.25)
project(OlyConsumer LANGUAGES CXX C)

# A game enables testing for its own tests; the check on the engine's tests depends on ctest looking here.
enable_testing()

option(OLY_TEST_OWN_SDL3 "Bring an SDL3 target before the engine" OFF)
set(OLY_TEST_REPOSITORY https://github.com/esliph/oly.git CACHE STRING "Where a refused package fetches the engine from")
set(OLY_TEST_TAG v0.0.0 CACHE STRING "What it fetches")

if(OLY_TEST_OWN_SDL3)
  add_library(SDL3::SDL3-static INTERFACE IMPORTED)
endif()

include(FetchContent)
# ./spur subproject-test sets FETCHCONTENT_SOURCE_DIR_OLY to the checkout, and engine-package-test sets that or oly_DIR. Only a
# refused package fetches, from OLY_TEST_REPOSITORY.
FetchContent_Declare(oly
  GIT_REPOSITORY ${OLY_TEST_REPOSITORY}
  GIT_TAG ${OLY_TEST_TAG}
  FIND_PACKAGE_ARGS CONFIG NAMES Oly)
FetchContent_MakeAvailable(oly)

add_subdirectory(plugins/tagger)

if(OLY_ENVIRONMENT STREQUAL "web")
  oly_add_game(consumer
    ENVIRONMENT web
    DIMENSION 2d
    SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/consumer.oly
    DEPENDS ecs app capi
    PLUGINS tagger)
elseif(OLY_ENVIRONMENT STREQUAL "native")
  oly_add_game(consumer
    ENVIRONMENT native
    DIMENSION 2d
    SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/consumer.oly
    SOURCES native/main.cpp
    DEPENDS ecs app
    PLUGINS tagger)
endif()
