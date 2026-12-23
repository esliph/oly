oly_add_test(MODULE recorder NAME event_log SOURCES event_log.cpp)
target_include_directories(recorder_event_log PRIVATE support)

# stb_image reads the pictures back.
oly_add_test(MODULE recorder NAME stills SOURCES stills.cpp)
target_include_directories(recorder_stills PRIVATE support)
target_include_directories(recorder_stills SYSTEM PRIVATE ${stb_SOURCE_DIR})

# Stands in for ffmpeg, which the images do not have. It links SDL for the main of SDL_main.h, with UTF-8 arguments on Windows.
add_executable(recorder_test_encoder test_encoder.cpp)
target_link_libraries(recorder_test_encoder PRIVATE ${OLY_SDL3_TARGET})
set_target_properties(recorder_test_encoder PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
oly_warnings(recorder_test_encoder)

oly_add_test(MODULE recorder NAME video SOURCES video.cpp)
target_include_directories(recorder_video PRIVATE support)
add_dependencies(recorder_video recorder_test_encoder)

oly_add_contract_death(MODULE recorder SOURCE contract_death.cpp
  CASES rate_zero rate_too_low still_negative still_not_finite still_same_name still_no_folder run_options_negative
    event_name_empty event_name_comma event_name_quote event_name_line_break)
