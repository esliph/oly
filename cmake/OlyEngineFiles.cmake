# The engine's own files that the functions of a game read, by key: APP_SCHEMA, LICENSE, TOOLCHAIN, SDL3_LICENSE,
# SCHEMA_COMMAND and SCHEMA_TOOL. The source configure and OlyConfig.cmake set them, each to its own layout.
#
# A global property and not a cache entry: the path of one mode would stay in the cache and be read in the other.

function(oly_set_engine_file key value)
  set_property(GLOBAL PROPERTY OLY_ENGINE_FILE_${key} "${value}")
endfunction()

function(oly_has_engine_file outputVariable key)
  get_property(isSet GLOBAL PROPERTY OLY_ENGINE_FILE_${key} SET)
  set(${outputVariable} ${isSet} PARENT_SCOPE)
endfunction()

function(oly_engine_file outputVariable key)
  oly_has_engine_file(isSet ${key})

  if(NOT isSet)
    message(FATAL_ERROR "oly_engine_file: no ${key}")
  endif()

  get_property(value GLOBAL PROPERTY OLY_ENGINE_FILE_${key})
  set(${outputVariable} "${value}" PARENT_SCOPE)
endfunction()
