oly_add_engine_plugin(NAME inspector DEPENDS core ecs assets app)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
