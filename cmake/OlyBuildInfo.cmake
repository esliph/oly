# What oly_add_game writes into the build information of a game. This file only defines functions, so
# cmake/tests/build_info.cmake can include it in script mode.

# oly_engine_commit(<outputVariable> <sourceDirectory>): the 40 hex digits of the commit checked out in <sourceDirectory>,
# with -dirty added when a tracked file changed, or unknown. Only the root of a repository counts: a copy of the engine
# without .git, inside the game's repository, must not report the game's commit.
function(oly_engine_commit outputVariable sourceDirectory)
  set(${outputVariable} unknown PARENT_SCOPE)

  find_package(Git QUIET)

  if(NOT GIT_FOUND)
    return()
  endif()

  execute_process(
    COMMAND ${GIT_EXECUTABLE} rev-parse --show-cdup
    WORKING_DIRECTORY ${sourceDirectory}
    OUTPUT_VARIABLE cdup
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE cdupResult
    ERROR_QUIET)

  if(NOT cdupResult EQUAL 0 OR NOT "${cdup}" STREQUAL "")
    return()
  endif()

  execute_process(
    COMMAND ${GIT_EXECUTABLE} rev-parse HEAD
    WORKING_DIRECTORY ${sourceDirectory}
    OUTPUT_VARIABLE head
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE headResult
    ERROR_QUIET)

  if(NOT headResult EQUAL 0 OR NOT "${head}" MATCHES "^[0-9a-f]+$")
    return()
  endif()

  execute_process(
    COMMAND ${GIT_EXECUTABLE} status --porcelain --untracked-files=no
    WORKING_DIRECTORY ${sourceDirectory}
    OUTPUT_VARIABLE changes
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE statusResult
    ERROR_QUIET)

  if(NOT statusResult EQUAL 0)
    return()
  endif()

  if("${changes}" STREQUAL "")
    set(${outputVariable} ${head} PARENT_SCOPE)
  else()
    set(${outputVariable} ${head}-dirty PARENT_SCOPE)
  endif()
endfunction()

# oly_game_version(<outputVariable> <oly.env path>): the value of OLY_GAME_VERSION, the last one when the key repeats;
# empty when the file or the key is missing. A value outside [0-9A-Za-z][0-9A-Za-z.+-]* stops the configure, since it ends
# in a file name and in a command line.
function(oly_game_version outputVariable envPath)
  set(${outputVariable} "" PARENT_SCOPE)

  if(NOT EXISTS ${envPath})
    return()
  endif()

  file(READ ${envPath} content)
  string(REPLACE "\r" "" content "${content}")
  # A ";" would split the list of matches below and hide the rest of a value from the check.
  string(REPLACE ";" "<semicolon>" content "${content}")
  string(REGEX MATCHALL "(^|\n)OLY_GAME_VERSION=[^\n]*" matches "${content}")

  if(NOT matches)
    return()
  endif()

  list(GET matches -1 last)
  string(REGEX REPLACE "^\n?OLY_GAME_VERSION=" "" version "${last}")

  if(NOT "${version}" MATCHES "^[0-9A-Za-z][0-9A-Za-z.+-]*$")
    message(FATAL_ERROR "OLY_GAME_VERSION in ${envPath} is '${version}': it must match [0-9A-Za-z][0-9A-Za-z.+-]*")
  endif()

  set(${outputVariable} "${version}" PARENT_SCOPE)
endfunction()
