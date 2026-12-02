oly_add_engine_plugin(NAME inspector DEPENDS core ecs app)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
