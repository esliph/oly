# Runs COMMAND (a ; list), requires exit 0 and checks the JSON in OUT: scenario is SCENARIO, step.p50 exists and, when
# TIMING is on, systems has at least one entry with a blocks count; and the measures of S2, S3, S4, S6, S7 and S8 exist (S8: two waves).
execute_process(
  COMMAND ${COMMAND}
  RESULT_VARIABLE exitCode
  ERROR_VARIABLE errorText
  OUTPUT_QUIET)

if(NOT exitCode EQUAL 0)
  message(FATAL_ERROR "expected exit code 0, got ${exitCode}; stderr: ${errorText}")
endif()

file(READ ${OUT} json)
string(JSON scenario GET "${json}" scenario)

if(NOT scenario STREQUAL SCENARIO)
  message(FATAL_ERROR "scenario is ${scenario}, expected ${SCENARIO}")
endif()

string(JSON median GET "${json}" step p50)

if(TIMING STREQUAL on)
  string(JSON systemCount LENGTH "${json}" systems)

  if(systemCount LESS 1)
    message(FATAL_ERROR "timing is on and systems is empty")
  endif()

  string(JSON blocks GET "${json}" systems 0 blocks)
endif()

if(SCENARIO STREQUAL S2)
  string(JSON allocationTotal GET "${json}" measures allocationsPerStep total)
endif()

if(SCENARIO STREQUAL S3)
  string(JSON transitionMedian GET "${json}" measures transitionsPerStep p50)
endif()

if(SCENARIO STREQUAL S6)
  string(JSON visitedEntities GET "${json}" measures visitedEntities)
endif()

if(SCENARIO STREQUAL S7)
  string(JSON residentP99 GET "${json}" measures segments resident p99)
  string(JSON streamingMax GET "${json}" measures segments streaming max)
  string(JSON ratio GET "${json}" measures ratio)
endif()

if(SCENARIO STREQUAL S4)
  string(JSON hordeBytes GET "${json}" measures horde bytes)
  string(JSON factoryRestore GET "${json}" measures factory restoreNanoseconds)

  if(hordeBytes LESS 1)
    message(FATAL_ERROR "S4 saved no bytes for the horde")
  endif()
endif()

if(SCENARIO STREQUAL S8 OR SCENARIO STREQUAL S8w)
  string(JSON waveCount LENGTH "${json}" measures waves)

  if(NOT waveCount EQUAL 2)
    message(FATAL_ERROR "${SCENARIO} with 120 steps should record 2 waves, got ${waveCount}")
  endif()
endif()
