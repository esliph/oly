# Runs COMMAND (a ; list), requires exit 0 and checks that the last entry of measures.waves in OUT has ARCHETYPES archetypes,
# LIVE_ENTITIES live entities and COLUMN_BYTES column bytes: the values the commit before phase 3a recorded.
execute_process(
  COMMAND ${COMMAND}
  RESULT_VARIABLE exitCode
  ERROR_VARIABLE errorText
  OUTPUT_QUIET)

if(NOT exitCode EQUAL 0)
  message(FATAL_ERROR "expected exit code 0, got ${exitCode}; stderr: ${errorText}")
endif()

file(READ ${OUT} json)
string(JSON waveCount LENGTH "${json}" measures waves)

if(waveCount LESS 1)
  message(FATAL_ERROR "S8 recorded no wave")
endif()

math(EXPR last "${waveCount} - 1")
string(JSON archetypes GET "${json}" measures waves ${last} archetypes)
string(JSON liveEntities GET "${json}" measures waves ${last} liveEntities)
string(JSON columnBytes GET "${json}" measures waves ${last} columnBytes)

if(NOT archetypes EQUAL ARCHETYPES OR NOT liveEntities EQUAL LIVE_ENTITIES OR NOT columnBytes EQUAL COLUMN_BYTES)
  message(FATAL_ERROR "last wave of S8: archetypes ${archetypes}, liveEntities ${liveEntities}, columnBytes ${columnBytes}; expected ${ARCHETYPES}, ${LIVE_ENTITIES}, ${COLUMN_BYTES}")
endif()
