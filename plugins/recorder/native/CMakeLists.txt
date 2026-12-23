oly_add_engine_plugin(NAME recorder DEPENDS core ecs app native_host)
# Private: only encoder.cpp calls SDL, to run the encoder.
target_link_libraries(oly_recorder PRIVATE ${OLY_SDL3_TARGET})
# stb_image_write is compiled into stills.cpp alone, so the package exports no target for it.
target_include_directories(oly_recorder SYSTEM PRIVATE $<BUILD_INTERFACE:${stb_SOURCE_DIR}>)
set_property(GLOBAL PROPERTY OLY_PLUGIN_LICENSE_recorder ${OLY_STB_LICENSE})

# Stands in for ffmpeg in the tests and the benchmark. It links SDL for the main of SDL_main.h, with UTF-8 arguments on Windows.
if(OLY_BUILD_TESTS OR OLY_BUILD_BENCH)
  add_executable(recorder_test_encoder tests/support/test_encoder.cpp)
  target_link_libraries(recorder_test_encoder PRIVATE ${OLY_SDL3_TARGET})
  set_target_properties(recorder_test_encoder PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)
  oly_warnings(recorder_test_encoder)
endif()

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()

if(OLY_BUILD_BENCH)
  add_subdirectory(bench)
endif()
