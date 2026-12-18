# Runs COMMAND (a ; list) and fails unless the exit code is EXIT_CODE and stderr contains TEXT.
# With OUT set, it also fails if that file exists after the run.
# With FULL_DISK_AT set, that path is a symbolic link to /dev/full during the run (a write through it fails), and it fails if the link is left.
if(OUT)
  file(REMOVE "${OUT}")
endif()

if(FULL_DISK_AT)
  file(REMOVE "${FULL_DISK_AT}")
  file(CREATE_LINK /dev/full "${FULL_DISK_AT}" SYMBOLIC)
endif()

execute_process(
  COMMAND ${COMMAND}
  RESULT_VARIABLE exitCode
  ERROR_VARIABLE errorText
  OUTPUT_QUIET)

if(NOT exitCode EQUAL EXIT_CODE)
  message(FATAL_ERROR "expected exit code ${EXIT_CODE}, got ${exitCode}; stderr: ${errorText}")
endif()

string(FIND "${errorText}" "${TEXT}" position)

if(position EQUAL -1)
  message(FATAL_ERROR "stderr does not contain \"${TEXT}\"; stderr: ${errorText}")
endif()

if(OUT AND EXISTS "${OUT}")
  message(FATAL_ERROR "${OUT} was written")
endif()

if(FULL_DISK_AT AND (EXISTS "${FULL_DISK_AT}" OR IS_SYMLINK "${FULL_DISK_AT}"))
  message(FATAL_ERROR "${FULL_DISK_AT} was left")
endif()
