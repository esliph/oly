oly_add_test(MODULE native_host NAME window SOURCES window.cpp)
set_tests_properties(native_host.window PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_test(MODULE native_host NAME input SOURCES input.cpp)
set_tests_properties(native_host.input PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_test(MODULE native_host NAME game SOURCES game.cpp)
set_tests_properties(native_host.game PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_test(MODULE native_host NAME distribution SOURCES distribution.cpp)

oly_add_test(MODULE native_host NAME event_filters SOURCES event_filters.cpp)
set_tests_properties(native_host.event_filters PROPERTIES ENVIRONMENT SDL_VIDEO_DRIVER=dummy)

oly_add_contract_death(MODULE native_host SOURCE contract_death.cpp CASES add_filter_inside_filter remove_filter_inside_filter remove_unknown_filter)

oly_add_test(MODULE native_host NAME crash_log SOURCES crash_log.cpp)

add_executable(native_host_crash_child crash_child.cpp)
target_link_libraries(native_host_crash_child PRIVATE oly::native_host)
set_target_properties(native_host_crash_child PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests OUTPUT_NAME crash_child)
target_link_options(native_host_crash_child PRIVATE -Wl,--build-id=sha1)
oly_warnings(native_host_crash_child)
oly_add_to_module_tests(native_host native_host_crash_child)

foreach(crashMode main pool abort terminate overflow two_threads same_second)
  add_test(NAME native_host.crash.${crashMode}
    COMMAND ${CMAKE_COMMAND} -DMODE=${crashMode} -DCHILD=$<TARGET_FILE:native_host_crash_child> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
      -DSCRATCH=${CMAKE_CURRENT_BINARY_DIR}/crash_${crashMode} -P ${CMAKE_CURRENT_SOURCE_DIR}/check_crash.cmake)

  # AddressSanitizer would take the signals before the handler under test does.
  set_tests_properties(native_host.crash.${crashMode} PROPERTIES
    PASS_REGULAR_EXPRESSION "crash ${crashMode} ok"
    SKIP_REGULAR_EXPRESSION "crash ${crashMode} skipped under Wine"
    ENVIRONMENT "ASAN_OPTIONS=handle_segv=0:handle_sigbus=0:handle_sigfpe=0:handle_sigill=0:handle_abort=0")
endforeach()
