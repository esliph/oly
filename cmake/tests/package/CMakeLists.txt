cmake_minimum_required(VERSION 3.25)
project(OlyPackageTest LANGUAGES CXX C)

option(PACKAGE_TEST_MISSING_ASSETS "Declare an asset folder that does not exist" OFF)

include(FetchContent)
# Never fetched: ./spur subproject-package sets FETCHCONTENT_SOURCE_DIR_OLY to the checkout, and engine-package-test sets
# oly_DIR.
FetchContent_Declare(oly
  GIT_REPOSITORY https://github.com/esliph/oly.git
  GIT_TAG v0.0.0
  FIND_PACKAGE_ARGS CONFIG NAMES Oly)
FetchContent_MakeAvailable(oly)

oly_add_game(packaged
  ENVIRONMENT native
  DIMENSION 2d
  SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/packaged.oly
  SOURCES main.cpp
  DEPENDS ecs app)

add_custom_command(
  OUTPUT ${CMAKE_BINARY_DIR}/generated_assets/made.txt
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated_assets
  COMMAND ${CMAKE_COMMAND} -E echo "made by the build" > ${CMAKE_BINARY_DIR}/generated_assets/made.txt
  VERBATIM)
add_custom_target(packaged_assets DEPENDS ${CMAKE_BINARY_DIR}/generated_assets/made.txt)

if(PACKAGE_TEST_MISSING_ASSETS)
  oly_game_assets(packaged DIRECTORY ${CMAKE_BINARY_DIR}/no_such_assets)
else()
  oly_game_assets(packaged DIRECTORY $<TARGET_FILE_DIR:packaged>/../generated_assets DEPENDS packaged_assets)
endif()
