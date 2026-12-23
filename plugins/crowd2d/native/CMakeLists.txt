oly_add_engine_plugin(NAME crowd2d DEPENDS core ecs app PLUGINS math)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
