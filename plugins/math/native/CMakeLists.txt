oly_add_engine_plugin(NAME math SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../math.oly DEPENDS core ecs app)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
