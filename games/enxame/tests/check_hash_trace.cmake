# Runs COMMAND (a ; list) with --hash-trace TRACE and --out OUT, requires exit 0 and fails unless TRACE has STEPS lines
# "<step> <hash>", counted from 1, the last hash being measures.worldHash in OUT. With REFERENCE set, TRACE must also
# equal that file byte for byte.
execute_process(
  COMMAND ${COMMAND} --hash-trace ${TRACE} --out ${OUT}
  RESULT_VARIABLE exitCode
  ERROR_VARIABLE errorText
  OUTPUT_QUIET)

if(NOT exitCode EQUAL 0)
  message(FATAL_ERROR "expected exit code 0, got ${exitCode}; stderr: ${errorText}")
endif()

file(STRINGS ${TRACE} lines)
list(LENGTH lines count)

if(NOT count EQUAL STEPS)
  message(FATAL_ERROR "${TRACE} has ${count} lines, expected ${STEPS}")
endif()

set(step 1)

foreach(line IN LISTS lines)
  if(NOT line MATCHES "^${step} 0x[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]$")
    message(FATAL_ERROR "line ${step} of ${TRACE} is '${line}', expected '${step} 0x<16 hex digits>'")
  endif()

  math(EXPR step "${step} + 1")
endforeach()

list(GET lines -1 lastLine)
string(REGEX REPLACE "^[0-9]+ " "" lastHash "${lastLine}")
file(READ ${OUT} json)
string(JSON measured GET "${json}" measures worldHash)

if(NOT lastHash STREQUAL measured)
  message(FATAL_ERROR "the last hash of ${TRACE} is ${lastHash}, but measures.worldHash is ${measured}")
endif()

if(DEFINED REFERENCE)
  file(READ ${TRACE} traceBytes)
  file(READ ${REFERENCE} referenceBytes)

  if(NOT traceBytes STREQUAL referenceBytes)
    message(FATAL_ERROR "${TRACE} differs from ${REFERENCE}")
  endif()
endif()
