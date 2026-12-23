# The package of a desktop game in a distribution (OLY_DISTRIBUTION): what oly_add_game installs and what oly package zips.

# oly_check_distribution(): stops a configure that asks for a distribution it cannot make.
function(oly_check_distribution)
  if(OLY_DISTRIBUTION AND EMSCRIPTEN)
    message(FATAL_ERROR "OLY_DISTRIBUTION is for native builds, not for Emscripten")
  endif()

  if(OLY_DISTRIBUTION AND NOT CMAKE_BUILD_TYPE STREQUAL "Release")
    message(FATAL_ERROR "OLY_DISTRIBUTION needs CMAKE_BUILD_TYPE Release, not '${CMAKE_BUILD_TYPE}'")
  endif()
endfunction()

# oly_game_assets(<target> DIRECTORY <folder> [DEPENDS <targets...>])
# Call it after oly_add_game. <folder> may hold generator expressions, such as $<TARGET_FILE_DIR:game>/assets, and goes to the
# package's assets/; the targets in DEPENDS fill it, and the package target waits for them. Without the call, the game's
# assets/ folder at the root of the project is used when it exists. A folder declared and missing stops the install.
function(oly_game_assets target)
  cmake_parse_arguments(ASSETS "" "DIRECTORY" "DEPENDS" ${ARGN})

  if(NOT TARGET ${target})
    message(FATAL_ERROR "oly_game_assets: ${target} is not a target; call oly_game_assets after oly_add_game")
  endif()

  if(NOT ASSETS_DIRECTORY)
    message(FATAL_ERROR "oly_game_assets: ${target} needs DIRECTORY <folder>")
  endif()

  set_property(TARGET ${target} PROPERTY OLY_ASSETS_DIRECTORY "${ASSETS_DIRECTORY}")
  set_property(TARGET ${target} PROPERTY OLY_ASSETS_DEPENDS "${ASSETS_DEPENDS}")
endfunction()

# Link options of a game in a distribution. A build id lets the symbols folder be named after the executable it belongs to.
function(_oly_package_link_options target)
  target_link_options(${target} PRIVATE -Wl,--build-id=sha1)

  if(WIN32)
    target_link_options(${target} PRIVATE -static)
  else()
    target_link_options(${target} PRIVATE -static-libstdc++ -static-libgcc)
  endif()
endfunction()

# The commands, as install(CODE) text, that write LICENSES.txt: the engine, SDL3, the compiler's runtime and the plugins that
# ship, each with the license file the build recorded for it.
function(_oly_package_license_code outputVariable target licensesFile)
  oly_engine_file(engineLicense LICENSE)
  set(entries "Oly|${engineLicense}")

  # SDL3 is fetched only for a build with the native host, which every game that opens a window links.
  oly_has_engine_file(hasSdl3 SDL3_LICENSE)

  if(hasSdl3)
    oly_engine_file(sdl3License SDL3_LICENSE)
    list(APPEND entries "SDL3|${sdl3License}")
  endif()

  list(APPEND entries "GCC runtime|${CMAKE_CURRENT_FUNCTION_LIST_DIR}/licenses/gcc-runtime.txt")

  if(WIN32)
    list(APPEND entries "mingw-w64 runtime|${CMAKE_CURRENT_FUNCTION_LIST_DIR}/licenses/mingw-w64-runtime.txt")
  endif()

  get_target_property(plugins ${target} OLY_SELECTED_PLUGINS)

  foreach(plugin IN LISTS plugins)
    get_property(pluginLicense GLOBAL PROPERTY OLY_PLUGIN_LICENSE_${plugin})

    if(pluginLicense)
      list(APPEND entries "plugin ${plugin}|${pluginLicense}")
    endif()
  endforeach()

  set(code "file(WRITE \"${licensesFile}\" \"Licenses of the software linked into this program.\\n\")\n")

  foreach(entry IN LISTS entries)
    string(REPLACE "|" ";" fields "${entry}")
    list(GET fields 0 title)
    list(GET fields 1 path)

    if(NOT EXISTS "${path}")
      message(FATAL_ERROR "${target}: the license file for ${title} is not at ${path}")
    endif()

    string(APPEND code "file(READ \"${path}\" licenseText)\nfile(APPEND \"${licensesFile}\" \"\\n================ ${title} ================\\n\\n\${licenseText}\\n\")\n")
  endforeach()

  set(${outputVariable} "${code}" PARENT_SCOPE)
endfunction()

# A shared SDL3 goes beside the executable, under the one name the loader asks for.
function(_oly_package_shared_sdl3 target)
  if(NOT TARGET ${OLY_SDL3_TARGET})
    return()
  endif()

  get_target_property(libraryType ${OLY_SDL3_TARGET} TYPE)

  if(NOT libraryType STREQUAL "SHARED_LIBRARY")
    return()
  endif()

  if(WIN32)
    install(FILES $<TARGET_FILE:${OLY_SDL3_TARGET}> DESTINATION package COMPONENT ${target}_package)
  else()
    install(FILES $<TARGET_FILE:${OLY_SDL3_TARGET}> DESTINATION package RENAME $<TARGET_SONAME_FILE_NAME:${OLY_SDL3_TARGET}> COMPONENT ${target}_package)
    set_property(TARGET ${target} PROPERTY INSTALL_RPATH "$ORIGIN")
  endif()
endfunction()

# Deferred to the end of the game's directory, so that oly_game_assets can come after oly_add_game.
function(_oly_package_game target)
  set(component ${target}_package)

  get_target_property(assetsDirectory ${target} OLY_ASSETS_DIRECTORY)
  get_target_property(assetsDependencies ${target} OLY_ASSETS_DEPENDS)

  if(NOT assetsDirectory AND EXISTS ${CMAKE_SOURCE_DIR}/assets)
    set(assetsDirectory ${CMAKE_SOURCE_DIR}/assets)
  endif()

  add_custom_target(${component} COMMENT "The package of ${target}")
  add_dependencies(${component} ${target})

  if(assetsDependencies)
    add_dependencies(${component} ${assetsDependencies})
  endif()

  # DESTDIR is in the environment of the install: cmake --install does not add it to CMAKE_INSTALL_PREFIX.
  set(prefix [[$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}]])

  install(TARGETS ${target} RUNTIME DESTINATION package COMPONENT ${component})
  _oly_package_shared_sdl3(${target})

  if(assetsDirectory)
    install(CODE "
set(assetFolder \"${assetsDirectory}\")
if(NOT IS_DIRECTORY \"\${assetFolder}\")
  message(FATAL_ERROR \"the asset folder \${assetFolder}, declared with oly_game_assets, does not exist\")
endif()
set(assetDestination \"${prefix}/package/assets\")
file(REMOVE_RECURSE \"\${assetDestination}\")
execute_process(COMMAND \"${CMAKE_COMMAND}\" -E copy_directory \"\${assetFolder}\" \"\${assetDestination}\" RESULT_VARIABLE copyResult)
if(NOT copyResult EQUAL 0)
  message(FATAL_ERROR \"copying the asset folder \${assetFolder} failed\")
endif()
" COMPONENT ${component})
  endif()

  _oly_package_license_code(licenseCode ${target} "${prefix}/package/LICENSES.txt")
  install(CODE "${licenseCode}" COMPONENT ${component})

  if(WIN32)
    set(platform windows)
  else()
    set(platform linux)
  endif()

  install(CODE "
set(OLY_EXECUTABLE \"${prefix}/package/$<TARGET_FILE_NAME:${target}>\")
set(OLY_SYMBOLS_ROOT \"${prefix}/symbols\")
set(OLY_PLATFORM ${platform})
set(OLY_OBJCOPY \"${CMAKE_OBJCOPY}\")
set(OLY_STRIP \"${CMAKE_STRIP}\")
set(OLY_OBJDUMP \"${CMAKE_OBJDUMP}\")
include(\"${CMAKE_CURRENT_FUNCTION_LIST_DIR}/package/split_symbols.cmake\")
" COMPONENT ${component})
endfunction()

# oly_package_game(<target>): the package rules of a native game, when this is a distribution.
function(oly_package_game target)
  if(NOT OLY_DISTRIBUTION)
    return()
  endif()

  _oly_package_link_options(${target})
  # The arguments of a deferred call are expanded when it runs, and ${target} is gone by then: EVAL expands it now.
  cmake_language(EVAL CODE "cmake_language(DEFER CALL _oly_package_game ${target})")
endfunction()
