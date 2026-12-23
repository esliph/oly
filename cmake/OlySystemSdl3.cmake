# _oly_system_sdl3_license(<outputVariable>): the license file of the SDL3 found, or empty.
function(_oly_system_sdl3_license outputVariable)
  set(license "${OLY_SDL3_LICENSE_FILE}")

  if(NOT license AND SDL3_DIR)
    # lib/cmake/SDL3, or lib/<architecture>/cmake/SDL3 on Debian.
    foreach(prefix ${SDL3_DIR}/../../.. ${SDL3_DIR}/../../../..)
      if(NOT license AND EXISTS ${prefix}/share/licenses/SDL3/LICENSE.txt)
        get_filename_component(license ${prefix}/share/licenses/SDL3/LICENSE.txt ABSOLUTE)
      endif()
    endforeach()
  endif()

  set(${outputVariable} "${license}" PARENT_SCOPE)
endfunction()

# oly_find_system_sdl3(): OLY_SDL3_TARGET is the SDL3 the game already has, or else the installed one.
function(oly_find_system_sdl3)
  if(NOT TARGET SDL3::SDL3-static AND NOT TARGET SDL3::SDL3)
    # Global: the game links the engine from a directory above the one that finds SDL3.
    find_package(SDL3 3.2 CONFIG REQUIRED GLOBAL)
  endif()

  if(TARGET SDL3::SDL3-static)
    set(sdl3Target SDL3::SDL3-static)
  else()
    set(sdl3Target SDL3::SDL3)
  endif()

  set(OLY_SDL3_TARGET ${sdl3Target} CACHE INTERNAL "The SDL3 the native host and the plugins link")

  _oly_system_sdl3_license(license)

  if(license)
    oly_set_engine_file(SDL3_LICENSE ${license})
  elseif(OLY_DISTRIBUTION)
    message(FATAL_ERROR "the SDL3 of OLY_USE_SYSTEM_SDL3 was installed without its license, which a distribution ships: pass -DOLY_SDL3_LICENSE_FILE=<file>")
  endif()
endfunction()
