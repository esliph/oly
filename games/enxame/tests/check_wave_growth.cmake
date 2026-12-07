# Runs COMMAND (a ; list), requires exit 0 and compares, for archetypes and columnBytes of measures.waves in OUT, the
# maximum of the later half of the waves with the maximum of the earlier half. EXPECT=bounded: later <= earlier (the
# World removes what earlier waves left). EXPECT=growing: later > earlier (row 14 without removal).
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

if(waveCount LESS 2)
  message(FATAL_ERROR "expected at least 2 waves, got ${waveCount}")
endif()

math(EXPR half "${waveCount} / 2")
math(EXPR last "${waveCount} - 1")

foreach(field archetypes columnBytes)
  set(earlier 0)
  set(later 0)

  foreach(index RANGE ${last})
    string(JSON value GET "${json}" measures waves ${index} ${field})

    if(index LESS half AND value GREATER earlier)
      set(earlier ${value})
    elseif(NOT index LESS half AND value GREATER later)
      set(later ${value})
    endif()
  endforeach()

  if(EXPECT STREQUAL "bounded" AND later GREATER earlier)
    message(FATAL_ERROR "${field}: maximum of the later waves ${later} is above the earlier ${earlier}")
  elseif(EXPECT STREQUAL "growing" AND NOT later GREATER earlier)
    message(FATAL_ERROR "${field}: maximum of the later waves ${later} is not above the earlier ${earlier}")
  endif()

  message(STATUS "${field}: earlier ${earlier}, later ${later}")
endforeach()
