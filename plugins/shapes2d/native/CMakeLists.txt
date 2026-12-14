oly_add_engine_plugin(NAME shapes2d SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/../shapes2d.oly DEPENDS core ecs app PLUGINS essentials2d)

if(OLY_BUILD_TESTS)
  add_subdirectory(tests)
endif()
