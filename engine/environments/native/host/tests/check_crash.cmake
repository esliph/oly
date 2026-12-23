# cmake -DMODE=<mode> -DCHILD=<crash_child> -DSCRATCH=<folder> [-DEMULATOR=<wine>] -P check_crash.cmake: copies the child into a
# folder named "João jogo", runs it in a mode that crashes it, and checks the log it leaves beside it.
cmake_minimum_required(VERSION 3.25)

# Wine 10 does not dispatch a stack overflow to the unhandled exception filter, with or without SetThreadStackGuarantee: the
# process ends before any handler runs. A real Windows does.
if(MODE STREQUAL "overflow" AND EMULATOR)
  message("crash overflow skipped under Wine")
  return()
endif()

set(folder "${SCRATCH}/João jogo")

file(REMOVE_RECURSE ${SCRATCH})
file(MAKE_DIRECTORY "${folder}")

get_filename_component(childName ${CHILD} NAME)

file(COPY ${CHILD} DESTINATION "${folder}")

if(MODE STREQUAL "same_second")
  file(WRITE "${folder}/crash-20261217-140534.log" "old")
endif()

execute_process(
  COMMAND ${EMULATOR} "${folder}/${childName}" ${MODE}
  WORKING_DIRECTORY ${SCRATCH}
  RESULT_VARIABLE result
  OUTPUT_QUIET
  ERROR_QUIET)

# Under Wine a crashed process now and then ends with 0 even if its filter does nothing, so only a native run checks how it ends.
if(NOT EMULATOR)
  if("${result}" STREQUAL "0")
    message(FATAL_ERROR "${MODE}: the child ended with 0, the crash was swallowed")
  endif()

  if(MODE STREQUAL "abort" OR MODE STREQUAL "terminate")
    set(expectedEnd "aborted")
  else()
    set(expectedEnd "Segmentation fault")
  endif()

  if(NOT "${result}" MATCHES "${expectedEnd}")
    message(FATAL_ERROR "${MODE}: the process ended with '${result}', expected '${expectedEnd}': it must end as without the handler")
  endif()
endif()

file(GLOB logs "${folder}/crash-*.log")
list(LENGTH logs logCount)

if(MODE STREQUAL "same_second")
  if(NOT logCount EQUAL 2)
    message(FATAL_ERROR "${MODE}: expected 2 logs, found ${logCount}")
  endif()

  file(READ "${folder}/crash-20261217-140534.log" old)

  if(NOT old STREQUAL "old")
    message(FATAL_ERROR "${MODE}: the log of the same second was overwritten")
  endif()

  set(log "${folder}/crash-20261217-140534-2.log")

  if(NOT EXISTS "${log}")
    message(FATAL_ERROR "${MODE}: crash-20261217-140534-2.log was not written")
  endif()
else()
  if(NOT logCount EQUAL 1)
    message(FATAL_ERROR "${MODE}: expected 1 log, found ${logCount}: ${logs}")
  endif()

  list(GET logs 0 log)
endif()

file(READ "${log}" content)

foreach(pattern
    "^oly crash log 1\n"
    "\ngame: crash_child\n"
    "\nversion: 1\\.2\\.3\n"
    "\nengine: 0\\.2\\.0 0123456789abcdef0123456789abcdef01234567\n"
    "\nplatform: (linux|windows)-x64\n"
    "\nmodule: crash_child(\\.exe)?\n"
    "\nbuild id: [0-9a-f]+\n"
    "\ndate: [0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]T[0-9][0-9]:[0-9][0-9]:[0-9][0-9]Z\n"
    "\nerror: [^\n]+\n"
    "\nthread: [0-9]+\n"
    "\nframe 0: [^\n]+\\+0x[0-9a-f]+\n"
    "\nframe 1: [^\n]+\\+0x[0-9a-f]+\n")
  if(NOT content MATCHES "${pattern}")
    message(FATAL_ERROR "${MODE}: the log does not match '${pattern}':\n${content}")
  endif()
endforeach()

if(content MATCHES "\r")
  message(FATAL_ERROR "${MODE}: the log has a carriage return")
endif()

message("crash ${MODE} ok")
