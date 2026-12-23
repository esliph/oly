oly_add_engine_plugin(NAME recorder DEPENDS core ecs app native_host)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
