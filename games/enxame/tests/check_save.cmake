# Runs the same headless run three ways and checks that a save changes nothing:
#   straight: ARGUMENTS, whose world hash must be HASH;
#   split:    ARGUMENTS with --save-at SPLIT --save <dir>/a.bin;
#   resumed:  ARGUMENTS with --restore <dir>/a.bin --resave <dir>/b.bin, whose world hash must be HASH too, and whose
#             resave must equal the save byte for byte.
# ARGUMENTS and COMMAND are ; lists; DIRECTORY holds the files of the three runs.
function(run label)
  execute_process(
    COMMAND ${COMMAND} ${ARGUMENTS} ${ARGN}
    RESULT_VARIABLE exitCode
    ERROR_VARIABLE errorText
    OUTPUT_QUIET)

  if(NOT exitCode EQUAL 0)
    message(FATAL_ERROR "the ${label} run exited with ${exitCode}; stderr: ${errorText}")
  endif()
endfunction()

function(expect_hash label file)
  file(READ ${file} json)
  string(JSON hash GET "${json}" measures worldHash)

  if(NOT hash STREQUAL HASH)
    message(FATAL_ERROR "world hash of the ${label} run of ${SCENARIO} is ${hash}, expected ${HASH}")
  endif()
endfunction()

file(REMOVE_RECURSE ${DIRECTORY})
file(MAKE_DIRECTORY ${DIRECTORY})

run(straight --out ${DIRECTORY}/straight.json)
expect_hash(straight ${DIRECTORY}/straight.json)

run(split --save-at ${SPLIT} --save ${DIRECTORY}/a.bin --out ${DIRECTORY}/split.json)
run(resumed --restore ${DIRECTORY}/a.bin --resave ${DIRECTORY}/b.bin --out ${DIRECTORY}/resumed.json)
expect_hash(resumed ${DIRECTORY}/resumed.json)

execute_process(
  COMMAND ${CMAKE_COMMAND} -E compare_files ${DIRECTORY}/a.bin ${DIRECTORY}/b.bin
  RESULT_VARIABLE differs)

if(NOT differs EQUAL 0)
  message(FATAL_ERROR "the resave of ${SCENARIO} differs from the save")
endif()
