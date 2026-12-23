cmake_minimum_required(VERSION 3.25)
project(Oly VERSION 0.2.0 LANGUAGES CXX C)

list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)

include(OlyEngineFiles)
include(OlyEnvironment)
include(OlyOptions)
include(OlyPackage)

oly_check_distribution()

oly_set_engine_file(APP_SCHEMA ${PROJECT_SOURCE_DIR}/engine/runtime/app/app.oly)
oly_set_engine_file(LICENSE ${PROJECT_SOURCE_DIR}/LICENSE)
oly_set_engine_file(TOOLCHAIN ${PROJECT_SOURCE_DIR}/toolchain.env)

include(OlyBuildInfo)
include(OlyWarnings)
include(OlyWasm)
include(Dependencies)
include(OlyModule)
include(OlyPlugin)
include(OlyGame)
include(OlyToolchain)

oly_check_build_toolchain()

# oly_add_game runs in the game's scope, where PROJECT_VERSION and PROJECT_SOURCE_DIR are the game's.
oly_engine_commit(olyEngineCommit ${PROJECT_SOURCE_DIR})
set(OLY_ENGINE_COMMIT "${olyEngineCommit}" CACHE INTERNAL "The commit of the engine's source, for the build information of a game")
set(OLY_ENGINE_VERSION "${PROJECT_VERSION}" CACHE INTERNAL "The engine's version, for the build information of a game")

enable_testing()

if(OLY_BUILD_TESTS)
  set(pluginOrderCases
    "independent_keep_list_order|order=\\[a,b\\]"
    "dependency_first|order=\\[a,b\\]"
    "schema_arguments|order=\\[--plugin,a=a\\.oly,--engine-plugin,c=c\\.oly,--uses,c=a\\]"
    "dependency_listed_after|order=\\[a,b\\]"
    "transitive|order=\\[a,b,c\\]"
    "shared_dependency_once|order=\\[a,b,c\\]"
    "cycle|plugin cycle: a -> b -> a"
    "unknown|unknown plugin z"
    "name_game|plugin name game is reserved: game, app and oly"
    "name_app|plugin name app is reserved: game, app and oly"
    "name_oly|plugin name oly is reserved: game, app and oly"
    "name_capital|plugin name Bad must match \\[a-z\\]\\[a-z0-9_\\]\\*"
    "name_digit_first|plugin name 2d must match \\[a-z\\]\\[a-z0-9_\\]\\*"
    "name_ok|order=\\[ok\\]"
    "dev_after_plugins|order=\\[c,a,b\\]"
    "dev_left_out|order=\\[c\\]"
    "dev_listed_twice|development plugin a is also in PLUGINS"
    "dev_needed|plugin b is in PLUGINS and depends on the development plugin a")

  foreach(pluginOrderCase IN LISTS pluginOrderCases)
    string(REPLACE "|" ";" fields "${pluginOrderCase}")
    list(GET fields 0 caseName)
    list(GET fields 1 expected)

    add_test(NAME oly.cmake.plugin_order.${caseName}
      COMMAND ${CMAKE_COMMAND} -DCASE=${caseName} -P ${PROJECT_SOURCE_DIR}/cmake/tests/plugin_order.cmake)
    set_tests_properties(oly.cmake.plugin_order.${caseName} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}")
  endforeach()

  set(dimensionCases
    "two_d|plugin=essentials2d"
    "three_d|plugin=essentials3d"
    "invalid|DIMENSION is 2d or 3d")

  foreach(dimensionCase IN LISTS dimensionCases)
    string(REPLACE "|" ";" fields "${dimensionCase}")
    list(GET fields 0 caseName)
    list(GET fields 1 expected)

    add_test(NAME oly.cmake.dimension.${caseName}
      COMMAND ${CMAKE_COMMAND} -DCASE=${caseName} -P ${PROJECT_SOURCE_DIR}/cmake/tests/dimension.cmake)
    set_tests_properties(oly.cmake.dimension.${caseName} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}")
  endforeach()

  set(buildInfoCases
    "commit_clean|commit=clean-ok"
    "commit_dirty|commit=dirty-ok"
    "commit_untracked_file_is_clean|commit=untracked-ok"
    "commit_inside_another_repository|commit=unknown"
    "commit_no_repository|commit=unknown"
    "version_crlf|version=\\[1\\.0\\.0\\+b1\\]"
    "version_last_line_without_newline|version=\\[1\\.2\\.3\\]"
    "version_missing_key|version=\\[\\]"
    "version_missing_file|version=\\[\\]"
    "version_invalid_slash|OLY_GAME_VERSION"
    "version_invalid_semicolon|OLY_GAME_VERSION")

  foreach(buildInfoCase IN LISTS buildInfoCases)
    string(REPLACE "|" ";" fields "${buildInfoCase}")
    list(GET fields 0 caseName)
    list(GET fields 1 expected)

    add_test(NAME oly.cmake.build_info.${caseName}
      COMMAND ${CMAKE_COMMAND} -DCASE=${caseName} -DSCRATCH=${CMAKE_CURRENT_BINARY_DIR}/build_info_${caseName} -P ${PROJECT_SOURCE_DIR}/cmake/tests/build_info.cmake)
    set_tests_properties(oly.cmake.build_info.${caseName} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}")
  endforeach()

  set(toolchainCases
    "emscripten_tested|toolchain ok"
    "emscripten_untested|Emscripten 3\.1\.70 is not the tested version 3\.1\.74"
    "emscripten_untested_allowed|untested Emscripten 3\.1\.70.*toolchain ok"
    "gcc_at_minimum|toolchain ok"
    "gcc_below|GCC 13\.2\.0 is older than the minimum 14"
    "mingw_below|MinGW GCC 13\.2\.0 is older than the minimum 14"
    "clang_unchecked|toolchain ok"
    "ninja_below|Ninja 1\.10\.1 is older than the minimum 1\.11"
    "cmake_below|CMake 3\.24\.0 is older than the minimum 3\.25"
    "missing_key|has no[^A-Z]*NINJA_MINIMUM"
    "real_file|toolchain ok"
    "cmake_minimum_matches|toolchain ok")

  foreach(toolchainCase IN LISTS toolchainCases)
    string(REPLACE "|" ";" fields "${toolchainCase}")
    list(GET fields 0 caseName)
    list(GET fields 1 expected)

    add_test(NAME oly.cmake.toolchain.${caseName}
      COMMAND ${CMAKE_COMMAND} -DCASE=${caseName} -DROOT=${PROJECT_SOURCE_DIR} -DSCRATCH=${CMAKE_CURRENT_BINARY_DIR}/toolchain_${caseName} -P ${PROJECT_SOURCE_DIR}/cmake/tests/toolchain.cmake)
    set_tests_properties(oly.cmake.toolchain.${caseName} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}")
  endforeach()

  set(packageCheckCases
    "fits_linux|refusal=\\[\\]"
    "fits_msvcrt|refusal=\\[\\]"
    "fits_ucrt|refusal=\\[\\]"
    "gcc_14_2_fits_a_14_4_package|refusal=\\[\\]"
    "emscripten|refusal=\\[a web game builds the engine from source\\]"
    "msvc|refusal=\\[it needs GCC's standard library [(]libstdc[+][+][)]\\]"
    "libcxx|refusal=\\[it needs GCC's standard library [(]libstdc[+][+][)]\\]"
    "no_macros|refusal=\\[it needs GCC's standard library [(]libstdc[+][+][)]\\]"
    "other_processor|refusal=\\[it is built for linux-x64\\]"
    "linux_package_on_windows|refusal=\\[it is built for linux-x64\\]"
    "windows_package_on_linux|refusal=\\[it is built for windows-x64-msvcrt\\]"
    "msvcrt_package_on_ucrt|refusal=\\[it uses the C runtime msvcrt, and this compiler the other one\\]"
    "ucrt_package_on_msvcrt|refusal=\\[it uses the C runtime ucrt, and this compiler the other one\\]"
    "older_gcc|refusal=\\[it needs GCC 14 or newer\\]"
    "older_glibc|refusal=\\[it needs glibc 2[.]38 or newer, and this system has 2[.]36\\]"
    "no_glibc|refusal=\\[it needs glibc 2[.]38 or newer, and this system has another C library\\]"
    "enable_asserts|refusal=\\[OLY_ENABLE_ASSERTS=0 needs the engine compiled with it\\]"
    "system_sdl3|refusal=\\[OLY_USE_SYSTEM_SDL3 needs the engine compiled against that SDL3\\]")

  foreach(packageCheckCase IN LISTS packageCheckCases)
    string(REPLACE "|" ";" fields "${packageCheckCase}")
    list(GET fields 0 caseName)
    list(GET fields 1 expected)

    add_test(NAME oly.cmake.package_check.${caseName}
      COMMAND ${CMAKE_COMMAND} -DCASE=${caseName} -P ${PROJECT_SOURCE_DIR}/cmake/tests/package_check.cmake)
    set_tests_properties(oly.cmake.package_check.${caseName} PROPERTIES PASS_REGULAR_EXPRESSION "${expected}")
  endforeach()
endif()

add_subdirectory(engine)

if(NOT EMSCRIPTEN OR OLY_BUILD_GAMES OR NOT PROJECT_IS_TOP_LEVEL)
  add_subdirectory(plugins)
endif()

if(OLY_INSTALL)
  include(OlyInstall)
  oly_install_package(${OLY_PACKAGE_PLATFORM})
endif()

if(PROJECT_IS_TOP_LEVEL)
  # Boundary manifest for oly.lint.boundaries: modules, plugins and games with their DEPENDS.
  function(oly_manifest_entries property outputVariable)
    get_property(entries GLOBAL PROPERTY ${property})
    set(json "")

    foreach(entry IN LISTS entries)
      string(REPLACE "|" ";" fields "${entry}")
      list(GET fields 0 name)
      list(GET fields 1 directory)
      list(GET fields 2 dependencies)

      if(dependencies STREQUAL "")
        set(dependencyArray "")
      else()
        string(REPLACE "," "\", \"" dependencyArray "\"${dependencies}\"")
      endif()

      list(APPEND json "{\"name\": \"${name}\", \"directory\": \"${directory}\", \"depends\": [${dependencyArray}]}")
    endforeach()

    list(JOIN json ", " joined)
    set(${outputVariable} "${joined}" PARENT_SCOPE)
  endfunction()

  oly_manifest_entries(OLY_MODULES moduleEntries)
  oly_manifest_entries(OLY_PLUGINS pluginEntries)
  oly_manifest_entries(OLY_GAMES gameEntries)

  file(WRITE ${CMAKE_BINARY_DIR}/oly_boundaries.json "{\"modules\": [${moduleEntries}], \"plugins\": [${pluginEntries}], \"games\": [${gameEntries}]}\n")

  if(NOT EMSCRIPTEN OR OLY_BUILD_GAMES)
    find_package(Python3 COMPONENTS Interpreter QUIET)

    if(Python3_FOUND)
      add_test(NAME oly.lint.boundaries
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tools/check_boundaries.py
                --root ${PROJECT_SOURCE_DIR} --manifest ${CMAKE_BINARY_DIR}/oly_boundaries.json)
      add_test(NAME oly.lint.boundaries_selftest
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tools/test_check_boundaries.py)
      add_test(NAME oly.lint.readme_example
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tools/check_readme_example.py
                --root ${PROJECT_SOURCE_DIR})
      add_test(NAME oly.lint.readme_example_selftest
        COMMAND ${Python3_EXECUTABLE} -I ${PROJECT_SOURCE_DIR}/tools/test_check_readme_example.py)
    endif()
  endif()

  if(OLY_BUILD_TESTS AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME oly.spurfile COMMAND sh ${PROJECT_SOURCE_DIR}/tools/test_spurfile.sh)
  endif()
endif()
