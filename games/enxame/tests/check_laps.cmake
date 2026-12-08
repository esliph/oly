# Runs COMMAND (a ; list), requires exit 0 and checks the JSON in OUT: S7 measured CHUNK_SOURCE (assets or naive), recorded
# two samples after the streaming laps, and the live chunk counts of the two are equal and not 0.
execute_process(
  COMMAND ${COMMAND}
  RESULT_VARIABLE exitCode
  ERROR_VARIABLE errorText
  OUTPUT_QUIET)

if(NOT exitCode EQUAL 0)
  message(FATAL_ERROR "expected exit code 0, got ${exitCode}; stderr: ${errorText}")
endif()

file(READ ${OUT} json)
string(JSON chunkSource GET "${json}" measures chunkSource)

if(NOT chunkSource STREQUAL CHUNK_SOURCE)
  message(FATAL_ERROR "expected chunk source ${CHUNK_SOURCE}, got ${chunkSource}")
endif()

string(JSON sampleCount LENGTH "${json}" measures segments streaming liveChunksAfterLap)

if(NOT sampleCount EQUAL 2)
  message(FATAL_ERROR "expected two lap samples, got ${sampleCount}")
endif()

string(JSON first GET "${json}" measures segments streaming liveChunksAfterLap 0)
string(JSON second GET "${json}" measures segments streaming liveChunksAfterLap 1)

if(NOT first EQUAL second OR first EQUAL 0)
  message(FATAL_ERROR "live chunks after the laps are ${first} and ${second}, expected two equal non-zero values")
endif()
