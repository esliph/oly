oly_add_engine_plugin(NAME sdl_renderer DEPENDS core app)
# Public: a draw system calls SDL on Device::renderer().
target_link_libraries(oly_sdl_renderer PUBLIC SDL3::SDL3-static)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
