# Runs COMMAND (a ; list), requires exit 0 and checks the profiler trace in TRACE against the run JSON in OUT: traceEvents is
# an array, the lanes "simulation" and "worker <k>" are named, every complete event has a numeric ts and dur, and every
# system of the run JSON appears as a "system" event.
cmake_policy(SET CMP0057 NEW)

file(REMOVE "${TRACE}")

execute_process(
  COMMAND ${COMMAND}
  RESULT_VARIABLE exitCode
  ERROR_VARIABLE errorText
  OUTPUT_QUIET)

if(NOT exitCode EQUAL 0)
  message(FATAL_ERROR "expected exit code 0, got ${exitCode}; stderr: ${errorText}")
endif()

file(READ ${TRACE} trace)
string(JSON eventsType TYPE "${trace}" traceEvents)

if(NOT eventsType STREQUAL ARRAY)
  message(FATAL_ERROR "traceEvents is ${eventsType}, expected ARRAY")
endif()

string(JSON eventCount LENGTH "${trace}" traceEvents)
set(laneNames "")
set(systemNames "")
set(spanCount 0)
math(EXPR lastEvent "${eventCount} - 1")

foreach(index RANGE ${lastEvent})
  string(JSON event GET "${trace}" traceEvents ${index})
  string(JSON phase GET "${event}" ph)
  string(JSON name GET "${event}" name)

  if(phase STREQUAL M AND name STREQUAL thread_name)
    string(JSON laneName GET "${event}" args name)
    list(APPEND laneNames "${laneName}")
  elseif(phase STREQUAL X)
    string(JSON timestampType TYPE "${event}" ts)
    string(JSON durationType TYPE "${event}" dur)

    if(NOT timestampType STREQUAL NUMBER OR NOT durationType STREQUAL NUMBER)
      message(FATAL_ERROR "event ${index} (${name}) has a ts of ${timestampType} and a dur of ${durationType}")
    endif()

    string(JSON category GET "${event}" cat)

    if(category STREQUAL system)
      list(APPEND systemNames "${name}")
    endif()

    math(EXPR spanCount "${spanCount} + 1")
  endif()
endforeach()

if(spanCount EQUAL 0)
  message(FATAL_ERROR "the trace has no complete event")
endif()

if(NOT "simulation" IN_LIST laneNames)
  message(FATAL_ERROR "no lane named simulation in: ${laneNames}")
endif()

set(workerLanes ${laneNames})
list(FILTER workerLanes INCLUDE REGEX "^worker [0-9]+$")

if(NOT workerLanes)
  message(FATAL_ERROR "no lane named worker <k> in: ${laneNames}")
endif()

file(READ ${OUT} json)
string(JSON systemCount LENGTH "${json}" systems)
math(EXPR lastSystem "${systemCount} - 1")

foreach(index RANGE ${lastSystem})
  string(JSON systemName GET "${json}" systems ${index} name)
  string(JSON systemPhase GET "${json}" systems ${index} phase)

  # The rebuild phases run once at registration, before the first frame, so a frame record holds no run of their systems.
  if(systemPhase MATCHES "::Rebuild[A-Za-z]*$")
    continue()
  endif()

  if(NOT "${systemName}" IN_LIST systemNames)
    message(FATAL_ERROR "the system ${systemName} of the run has no event in the trace")
  endif()
endforeach()
