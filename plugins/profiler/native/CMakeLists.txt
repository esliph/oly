oly_add_engine_plugin(NAME profiler DEPENDS core app)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
