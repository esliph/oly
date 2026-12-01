oly_add_engine_plugin(NAME camera2d SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../camera2d.oly DEPENDS core ecs app input)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
