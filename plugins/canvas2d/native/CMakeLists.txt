oly_add_engine_plugin(NAME canvas2d DEPENDS core ecs assets app native_host PLUGINS math render2d)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()

if(OLY_BUILD_BENCH)
  add_subdirectory(bench)
endif()
