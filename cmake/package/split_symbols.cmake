# Run at install time by the package rules of oly_add_game, with OLY_EXECUTABLE, OLY_SYMBOLS_ROOT, OLY_PLATFORM (linux or
# windows), OLY_OBJCOPY, OLY_STRIP and OLY_OBJDUMP set. Moves the debug information of the installed executable to
# <OLY_SYMBOLS_ROOT>/<build id>/<name>.debug and strips the executable, which keeps its build id.
foreach(tool OBJCOPY STRIP OBJDUMP)
  if(NOT OLY_${tool})
    message(FATAL_ERROR "CMAKE_${tool} is not set: the package needs it to split the debug information from the executable")
  endif()
endforeach()

# The Linux id is the descriptor of the .note.gnu.build-id note, the Windows one the signature of the RSDS entry, as objdump -p
# prints it. The same two readings are in the crash handler, which writes the id into the log.
function(oly_read_build_id outputVariable)
  if(OLY_PLATFORM STREQUAL "windows")
    execute_process(COMMAND ${OLY_OBJDUMP} -p ${OLY_EXECUTABLE} OUTPUT_VARIABLE dump RESULT_VARIABLE result)

    if(result EQUAL 0 AND "${dump}" MATCHES "signature ([0-9a-f]+)")
      set(${outputVariable} ${CMAKE_MATCH_1} PARENT_SCOPE)
    endif()

    return()
  endif()

  execute_process(COMMAND ${OLY_OBJDUMP} -s -j .note.gnu.build-id ${OLY_EXECUTABLE} OUTPUT_VARIABLE dump RESULT_VARIABLE result ERROR_QUIET)

  if(NOT result EQUAL 0)
    return()
  endif()

  string(REPLACE "\n" ";" lines "${dump}")
  set(hex "")

  foreach(line IN LISTS lines)
    if("${line}" MATCHES "^ [0-9a-f]+ ([0-9a-f]+) ?([0-9a-f]*) ?([0-9a-f]*) ?([0-9a-f]*)")
      string(APPEND hex "${CMAKE_MATCH_1}${CMAKE_MATCH_2}${CMAKE_MATCH_3}${CMAKE_MATCH_4}")
    endif()
  endforeach()

  # namesz, descsz, type and "GNU\0", four bytes each, then the descriptor. descsz is little-endian.
  string(LENGTH "${hex}" hexLength)

  if(hexLength LESS 32)
    return()
  endif()

  string(SUBSTRING "${hex}" 8 2 firstByte)
  math(EXPR descriptorBytes "0x${firstByte}")
  math(EXPR needed "32 + 2 * ${descriptorBytes}")

  if(hexLength LESS needed OR descriptorBytes EQUAL 0)
    return()
  endif()

  math(EXPR descriptorLength "2 * ${descriptorBytes}")
  string(SUBSTRING "${hex}" 32 ${descriptorLength} descriptor)

  set(${outputVariable} ${descriptor} PARENT_SCOPE)
endfunction()

oly_read_build_id(buildId)

if(NOT buildId)
  message(FATAL_ERROR "${OLY_EXECUTABLE} has no build id: the game's target must link with -Wl,--build-id=sha1")
endif()

get_filename_component(executableName ${OLY_EXECUTABLE} NAME)
set(symbolsFolder ${OLY_SYMBOLS_ROOT}/${buildId})

file(REMOVE_RECURSE ${symbolsFolder})
file(MAKE_DIRECTORY ${symbolsFolder})

execute_process(COMMAND ${OLY_OBJCOPY} --only-keep-debug ${OLY_EXECUTABLE} ${symbolsFolder}/${executableName}.debug RESULT_VARIABLE result)

if(NOT result EQUAL 0)
  message(FATAL_ERROR "${OLY_OBJCOPY} --only-keep-debug failed on ${OLY_EXECUTABLE}")
endif()

execute_process(COMMAND ${OLY_STRIP} ${OLY_EXECUTABLE} RESULT_VARIABLE result)

if(NOT result EQUAL 0)
  message(FATAL_ERROR "${OLY_STRIP} failed on ${OLY_EXECUTABLE}")
endif()

message(STATUS "Symbols of ${executableName}: ${symbolsFolder}")
