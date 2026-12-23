oly_add_engine_plugin(NAME sdl_renderer DEPENDS core app)
# Public: a draw system calls SDL on Device::renderer().
target_link_libraries(oly_sdl_renderer PUBLIC ${OLY_SDL3_TARGET})

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()

if(OLY_BUILD_BENCH)
  add_subdirectory(bench)
endif()
